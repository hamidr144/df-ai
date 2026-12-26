#include "ai.h"
#include "population.h"

#include <algorithm>
#include <vector>

#include "modules/Military.h"
#include "modules/Units.h"

#include "df/building.h"
#include "df/entity_position.h"
#include "df/entity_position_assignment.h"
#include "df/global_objects.h"
#include "df/historical_entity.h"
#include "df/plotinfost.h"
#include "df/squad.h"
#include "df/squad_barracks_infost.h"
#include "df/squad_order_kill_listst.h"
#include "df/squad_position.h"
#include "df/squad_use_flags.h"
#include "df/unit.h"
#include "df/unit_labor.h"
#include "df/world.h"

REQUIRE_GLOBAL(cur_year);
REQUIRE_GLOBAL(cur_year_tick);
REQUIRE_GLOBAL(plotinfo);
REQUIRE_GLOBAL(world);

namespace
{
bool squad_kill_list_contains(df::squad *squad, int32_t unit_id)
{
    if (!squad)
    {
        return false;
    }
    for (auto order : squad->orders)
    {
        if (auto kill = virtual_cast<df::squad_order_kill_listst>(order))
        {
            if (std::find(kill->units.begin(), kill->units.end(), unit_id) != kill->units.end())
            {
                return true;
            }
        }
    }
    return false;
}

bool squad_has_occupied_position(df::squad *squad)
{
    if (!squad)
    {
        return false;
    }
    for (auto pos : squad->positions)
    {
        if (pos && pos->occupant != -1)
        {
            return true;
        }
    }
    return false;
}

// Fill the free (occupant == -1) positions of sq from draft_pool,
// starting at pool_index and advancing it past every candidate
// tried. Position 0 is skipped: Military::addToSquad refuses to
// change the squad commander, so trying it would consume the whole
// pool on the first slot. Candidates addToSquad rejects (already
// in a squad, no historical figure, ...) are skipped for the same
// slot.
void fill_squad_from_pool(df::squad *sq, std::vector<df::unit *> & draft_pool, size_t & pool_index)
{
    if (!sq)
    {
        return;
    }
    for (size_t position_index = 0; position_index < sq->positions.size(); ++position_index)
    {
        if (position_index == 0)
        {
            continue;
        }
        df::squad_position *pos = sq->positions[position_index];
        if (pos && pos->occupant != -1)
        {
            continue;
        }
        while (pool_index < draft_pool.size())
        {
            df::unit *candidate = draft_pool[pool_index++];
            if (!candidate)
            {
                continue;
            }
            if (Military::addToSquad(candidate->id, sq->id, int32_t(position_index)))
            {
                // Drafted dwarves must stop being picked for
                // dig/woodcutting postings now that they are in
                // a squad (Population::update no longer re-grants
                // these labours to squad members).
                candidate->status.labors[unit_labor::MINE] = false;
                candidate->status.labors[unit_labor::CUTWOOD] = false;
                candidate->status.labors[unit_labor::HUNT] = false;
                break;
            }
        }
    }
}

} // namespace

bool Population::military_squad_attack_unit(color_ostream & out, df::squad *squad, df::unit *u, const std::string & reason)
{
    if (!squad || !u || Units::isOwnCiv(u) || Units::isDead(u))
    {
        return false;
    }

    df::squad_order_kill_listst *first_kill = nullptr;
    for (auto order : squad->orders)
    {
        if (auto kill = virtual_cast<df::squad_order_kill_listst>(order))
        {
            if (std::find(kill->units.begin(), kill->units.end(), u->id) != kill->units.end())
            {
                return false;
            }
            if (!first_kill)
            {
                first_kill = kill;
            }
        }
    }

    if (first_kill)
    {
        first_kill->units.push_back(u->id);
    }
    else
    {
        auto order = df::allocate<df::squad_order_kill_listst>();
        if (cur_year)
        {
            order->year = *cur_year;
        }
        if (cur_year_tick)
        {
            order->year_tick = *cur_year_tick;
        }
        order->units.push_back(u->id);
        squad->orders.push_back(order);
    }

    ai.debug(out, "military: ordering squad " + AI::describe_name(squad->name) + " to kill " + AI::describe_unit(u) + ": " + reason);
    return true;
}

bool Population::military_all_squads_attack_unit(color_ostream & out, df::unit *u, const std::string & reason)
{
    if (!u || !plotinfo || !plotinfo->main.fortress_entity)
    {
        return false;
    }
    bool any = false;
    for (auto squad_id : plotinfo->main.fortress_entity->squads)
    {
        if (df::squad *squad = df::squad::find(squad_id))
        {
            any = military_squad_attack_unit(out, squad, u, reason) || any;
        }
    }
    return any;
}

bool Population::military_random_squad_attack_unit(color_ostream & out, df::unit *u, const std::string & reason)
{
    if (!u || !plotinfo || !plotinfo->main.fortress_entity)
    {
        return false;
    }
    // Deterministic: the first fortress squad with an occupied
    // position that does not already target u. Legacy scoring and
    // randomness are dropped.
    for (auto squad_id : plotinfo->main.fortress_entity->squads)
    {
        df::squad *squad = df::squad::find(squad_id);
        if (!squad || !squad_has_occupied_position(squad) || squad_kill_list_contains(squad, u->id))
        {
            continue;
        }
        return military_squad_attack_unit(out, squad, u, reason);
    }
    return false;
}

bool Population::military_cancel_attack_order(color_ostream & out, df::squad *squad, df::unit *u, const std::string & reason)
{
    if (!squad || !u)
    {
        return false;
    }
    bool removed = false;
    for (auto it = squad->orders.begin(); it != squad->orders.end();)
    {
        if (auto kill = virtual_cast<df::squad_order_kill_listst>(*it))
        {
            bool erased_here = false;
            while (std::find(kill->units.begin(), kill->units.end(), u->id) != kill->units.end())
            {
                kill->units.erase(std::find(kill->units.begin(), kill->units.end(), u->id));
                erased_here = true;
            }
            if (erased_here)
            {
                removed = true;
            }
            if (kill->units.empty())
            {
                // Only delete an order this pass emptied. An order
                // that was already empty (e.g. issued by the game
                // and fulfilled) is left alone.
                if (erased_here)
                {
                    delete *it;
                    it = squad->orders.erase(it);
                    continue;
                }
            }
        }
        ++it;
    }
    if (removed)
    {
        ai.debug(out, "military: cancelling squad " + AI::describe_name(squad->name) + " order to kill " + AI::describe_unit(u) + ": " + reason);
    }
    return removed;
}

bool Population::military_cancel_attack_order(color_ostream & out, df::unit *u, const std::string & reason)
{
    if (!u || !plotinfo || !plotinfo->main.fortress_entity)
    {
        return false;
    }
    bool any = false;
    for (auto squad_id : plotinfo->main.fortress_entity->squads)
    {
        if (df::squad *squad = df::squad::find(squad_id))
        {
            any = military_cancel_attack_order(out, squad, u, reason) || any;
        }
    }
    return any;
}

void Population::update_military(color_ostream & out)
{
    if (!config.military)
    {
        return;
    }

    // Throttle, mirroring Camera: act only every 100th enabled
    // pass, advancing the counter even when the guards below
    // reject this pass so a transient guard failure cannot cause
    // a burst of squad work once the view returns.
    ++military_counter;
    if (military_counter > 1000000)
    {
        // Reset to 1, not 0, so this reset pass does not act
        // again on the % 100 == 0 check below.
        military_counter = 1;
    }
    if ((military_counter % 100) != 0)
    {
        return;
    }

    if (!Core::getInstance().isMapLoaded() || !Core::getInstance().isWorldLoaded() || !world || !plotinfo || !plotinfo->main.fortress_entity)
    {
        return;
    }
    df::historical_entity *fort = plotinfo->main.fortress_entity;

    // Draft pool: active citizens who are adult, alive and sane,
    // in no squad, holding no noble position, and with HUNT off.
    // MINE/CUTWOOD are deliberately not excluded: Population::update
    // grants one of them to every non-squad citizen on each pass,
    // so requiring them off would leave this pool empty; drafted
    // units have those labours cleared in fill_squad_from_pool.
    // world->units.active already restricts to active units.
    std::vector<df::unit *> draft_pool;
    for (auto u : world->units.active)
    {
        if (!u || !Units::isCitizen(u) || !Units::isAdult(u) || !Units::isAlive(u) || !Units::isSane(u))
        {
            continue;
        }
        if (u->military.squad_id != -1)
        {
            continue;
        }
        std::vector<Units::NoblePosition> noble_positions;
        Units::getNoblePositions(&noble_positions, u);
        if (!noble_positions.empty())
        {
            continue;
        }
        if (u->status.labors[unit_labor::HUNT])
        {
            continue;
        }
        draft_pool.push_back(u);
    }

    // First valid fortress squad, if any (a stale id in
    // fort->squads must not hide a later valid one).
    df::squad *sq = nullptr;
    for (auto squad_id : fort->squads)
    {
        if (df::squad *found = df::squad::find(squad_id))
        {
            sq = found;
            break;
        }
    }

    if (!sq)
    {
        // First unclaimed squad assignment whose position has a
        // positive squad size. No such assignment (or a failed
        // makeSquad) defers squad creation to a later pass.
        df::entity_position_assignment *assignment = nullptr;
        for (auto candidate : fort->positions.assignments)
        {
            if (!candidate || candidate->squad_id != -1)
            {
                continue;
            }
            for (auto position : fort->positions.own)
            {
                if (position && position->id == candidate->position_id && position->squad_size > 0)
                {
                    assignment = candidate;
                    break;
                }
            }
            if (assignment)
            {
                break;
            }
        }
        if (!assignment)
        {
            return;
        }
        sq = Military::makeSquad(assignment->id);
        if (!sq)
        {
            return;
        }
    }
    // Otherwise sq is the first existing squad, topped up below.

    size_t pool_index = 0;
    fill_squad_from_pool(sq, draft_pool, pool_index);

    // Barracks: assign a ready one to sq only when dug and fully
    // built, and only once. A missing/unfinished barracks never
    // blocks squad creation or filling above.
    {
        int32_t barracks_bld_id = -1;
        ai.find_room(room_type::barracks, [&](room *r) -> bool
        {
            if (!r || r->status < room_status::dug || r->bld_id == -1)
            {
                return false;
            }
            auto bld = df::building::find(r->bld_id);
            if (!bld || bld->getBuildStage() < bld->getMaxBuildStage())
            {
                return false;
            }
            barracks_bld_id = r->bld_id;
            return true;
        });
        if (barracks_bld_id != -1)
        {
            bool already_assigned = false;
            for (auto room_info : sq->rooms)
            {
                if (room_info && room_info->building_id == barracks_bld_id)
                {
                    already_assigned = true;
                    break;
                }
            }
            if (!already_assigned)
            {
                df::squad_use_flags flags;
                flags.whole = 0;
                flags.bits.sleep = true;
                flags.bits.train = true;
                flags.bits.indiv_eq = true;
                flags.bits.squad_eq = true;
                Military::updateRoomAssignments(sq->id, barracks_bld_id, flags);
            }
        }
    }

    // tag_enemies re-checks config.military itself; update_military
    // is only called when enabled, and the gate covers direct
    // callers.
    ai.tag_enemies(out);
}
