#include "ai.h"
#include "plan.h"

#include <algorithm>

#include "modules/Buildings.h"
#include "modules/Units.h"

#include "df/building.h"
#include "df/building_civzonest.h"
#include "df/building_type.h"
#include "df/civzone_type.h"
#include "df/entity_position.h"
#include "df/entity_position_assignment.h"
#include "df/global_objects.h"
#include "df/historical_entity.h"
#include "df/historical_figure.h"
#include "df/histfig_entity_link.h"
#include "df/histfig_entity_link_positionst.h"
#include "df/plotinfost.h"
#include "df/unit.h"
#include "df/unit_labor.h"
#include "df/world.h"

REQUIRE_GLOBAL(cur_year);
REQUIRE_GLOBAL(plotinfo);
REQUIRE_GLOBAL(world);

// Manager appointment + office.
//
// Manager orders inserted directly into world->manager_orders.all
// stay unvalidated: only a manager noble with an assigned office
// turns them into workshop jobs. Live verification on 24 Dec 2026
// (Lua appointment on the group_id entity, office civzone on a dug
// room) created the office and the appointment; setting
// validated/active by hand did not generate any jobs. This code
// mirrors the appointment pattern used by dfhack's dead-noble.lua
// (ensure_assignment + histfig_entity_link_positionst +
// assignments_by_type caches + evaluate flags) and creates an
// Office civzone on the first dug non-primary room. Idempotent:
// returns early when a MANAGER assignment already exists or an
// Office civzone is already assigned to the manager.
bool Plan::office_exists_for(df::unit *manager) const
{
    if (!world || !manager)
    {
        return false;
    }
    for (auto *bld : world->buildings.all)
    {
        auto *zone = virtual_cast<df::building_civzonest>(bld);
        if (zone && zone->type == civzone_type::Office &&
            zone->assigned_unit_id == manager->id)
        {
            return true;
        }
    }
    return false;
}

bool Plan::appoint_manager(color_ostream & out, df::unit *unit)
{
    if (!plotinfo || !world || !unit || unit->hist_figure_id < 0)
    {
        return false;
    }
    df::historical_entity *entity = df::historical_entity::find(plotinfo->group_id);
    if (!entity)
    {
        return false;
    }
    df::entity_position *def = nullptr;
    for (auto *pos : entity->positions.own)
    {
        if (pos && pos->code == "MANAGER")
        {
            def = pos;
            break;
        }
    }
    if (!def)
    {
        ai.debug(out, "manager appointment: no MANAGER position on group entity");
        return false;
    }
    df::entity_position_assignment *assignment = nullptr;
    for (auto *a : entity->positions.assignments)
    {
        if (a && a->position_id == def->id)
        {
            assignment = a;
            break;
        }
    }
    if (assignment && assignment->histfig >= 0)
    {
        return true; // already appointed (by us or the player)
    }
    if (!assignment)
    {
        assignment = new df::entity_position_assignment();
        assignment->id = entity->positions.next_assignment_id++;
        assignment->position_id = def->id;
        assignment->st_id = -1;
        assignment->flags.set(entity_position_profile_flags::active);
        entity->positions.assignments.push_back(assignment);
    }
    df::historical_figure *hf = df::historical_figure::find(unit->hist_figure_id);
    if (!hf)
    {
        return false;
    }
    bool already_linked = false;
    for (auto *link : hf->entity_links)
    {
        if (virtual_cast<df::histfig_entity_link_positionst>(link) &&
            link->entity_id == entity->id)
        {
            already_linked = true;
            break;
        }
    }
    assignment->histfig = hf->id;
    assignment->histfig2 = hf->id;
    assignment->st_id = -1;
    assignment->flags.set(entity_position_profile_flags::active);
    if (!already_linked)
    {
        auto *link = df::allocate<df::histfig_entity_link_positionst>();
        if (!link)
        {
            return false;
        }
        link->entity_id = entity->id;
        link->assignment_id = assignment->id;
        link->link_strength = 100;
        link->start_year = cur_year ? *cur_year : 0;
        hf->entity_links.push_back(link);
    }
    for (size_t i = 0; i < def->responsibilities.size(); i++)
    {
        if (!def->responsibilities[i])
        {
            continue;
        }
        auto &vec = entity->assignments_by_type[i];
        if (std::find(vec.begin(), vec.end(), assignment) == vec.end())
        {
            vec.push_back(assignment);
        }
    }
    entity->flags.bits.evaluate_position_profile_activity = true;
    ai.debug(out, "appointed unit " + std::to_string(unit->id) + " as MANAGER");
    return true;
}

bool Plan::create_office(color_ostream & out, df::unit *manager)
{
    // First dug room with no primary building (e.g. a releasecage)
    // hosts the office; it has no other construction duty.
    for (room *r : rooms_and_corridors)
    {
        if (r->status != room_status::dug || r == fort_entrance ||
            r->outdoor || r->type == room_type::corridor)
        {
            continue;
        }
        bool has_primary = r->type == room_type::stockpile ||
                           r->type == room_type::workshop ||
                           r->type == room_type::furnace ||
                           r->type == room_type::farmplot;
        if (has_primary)
        {
            continue;
        }
        df::building *bld = Buildings::allocInstance(r->min, building_type::Civzone);
        if (!bld)
        {
            return false;
        }
        if (!Buildings::setSize(bld, r->size()))
        {
            delete bld;
            return false;
        }
        if (!Buildings::constructAbstract(bld))
        {
            delete bld;
            return false;
        }
        auto *zone = virtual_cast<df::building_civzonest>(bld);
        if (!zone)
        {
            return false;
        }
        zone->type = civzone_type::Office;
        // Zones are active by default in the game (quickfort sets
        // spec_sub_flag.active); without it the manager cancels
        // ManageWorkOrders with "Need office".
        zone->spec_sub_flag.bits.active = true;
        zone->assigned_unit_id = manager->id;
        zone->assigned_units.push_back(manager->id);
        ai.debug(out, "created manager office on " + AI::describe_room(r) +
                          " (bld " + std::to_string(bld->id) + ")");
        return true;
    }
    return false;
}

void Plan::ensure_manager(color_ostream & out)
{
    if (!world || !plotinfo)
    {
        return;
    }
    // Pin to an existing MANAGER appointment on the group entity:
    // re-picking a different citizen every update created duplicate
    // Office civzones (verified live 24 Dec 2026).
    df::unit *manager = nullptr;
    if (auto *entity = df::historical_entity::find(plotinfo->group_id))
    {
        for (auto *pos : entity->positions.own)
        {
            if (!pos || pos->code != "MANAGER")
            {
                continue;
            }
            for (auto *a : entity->positions.assignments)
            {
                if (a && a->position_id == pos->id && a->histfig >= 0)
                {
                    for (int32_t id : ai.pop.citizen)
                    {
                        auto *u = df::unit::find(id);
                        if (u && u->hist_figure_id == a->histfig)
                        {
                            manager = u;
                            break;
                        }
                    }
                    break;
                }
            }
            break;
        }
    }
    if (!manager)
    {
        // Pick a non-miner citizen so the two miners stay available.
        for (int32_t id : ai.pop.citizen)
        {
            df::unit *u = df::unit::find(id);
            if (!u || !Units::isCitizen(u) || Units::isBaby(u) ||
                u->status.labors[unit_labor::MINE] || u->hist_figure_id < 0)
            {
                continue;
            }
            manager = u;
            break;
        }
    }
    if (!manager)
    {
        return;
    }
    if (!appoint_manager(out, manager))
    {
        return;
    }
    if (!office_exists_for(manager))
    {
        create_office(out, manager);
    }
}
