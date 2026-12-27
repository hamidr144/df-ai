#include "ai.h"
#include "debug.h"
#include "plan.h"

#include <algorithm>
#include <cstdlib>

#include "modules/Job.h"
#include "modules/Maps.h"
#include "modules/Units.h"

#include "df/building.h"
#include "df/building_farmplotst.h"
#include "df/general_ref.h"
#include "df/global_objects.h"
#include "df/item.h"
#include "df/job.h"
#include "df/job_skill.h"
#include "df/tile_designation.h"
#include "df/unit.h"
#include "df/unit_labor.h"
#include "df/world.h"

REQUIRE_GLOBAL(cur_year);
REQUIRE_GLOBAL(cur_year_tick);
REQUIRE_GLOBAL(world);

void Plan::update(color_ostream & out)
{
    if (!Core::getInstance().isMapLoaded() || !world)
    {
        blocked_reason = !world ? "world is not loaded" : "no map is loaded";
        return;
    }
    if (!cur_year || !cur_year_tick)
    {
        return;
    }

    int64_t now = absolute_tick(*cur_year, *cur_year_tick);
    if (last_update_tick >= 0 && now - last_update_tick < kUpdateIntervalTicks)
    {
        return;
    }
    last_update_tick = now;

    if (!setup_done && !layout_rejected)
    {
        if (setup_attempts >= kMaxSetupAttempts)
        {
            return;
        }
        if (last_setup_attempt_tick >= 0 && now - last_setup_attempt_tick < kSetupRetryIntervalTicks)
        {
            return;
        }
        setup_blueprint(out);
    }

    if (!setup_done)
    {
        return;
    }
    if (layout_rejected)
    {
        // Layout rejected: no new digging and no setup retries, but
        // construction and assignment for already-dug rooms must
        // still progress (e.g. planting a farmplot built before
        // the rejection). Mirror the other progress_construction
        // call sites: only once single_room_done.
        if (single_room_done)
        {
            ensure_manager(out);
            progress_construction(out);
            assign(out);
        }
        return;
    }
    if (!selected_room)
    {
        // Layout was selected but no room designated yet (e.g. setup
        // happened in startup(), before the first throttled update).
        // select_and_dig() is idempotent: it returns immediately once
        // a room is selected, and only designates a tile once.
        select_and_dig(out);
        if (!selected_room)
        {
            return;
        }
    }

    // Monitor the currently designated room. Completion requires the
    // whole access chain dug, not just the target: the target can
    // open up through a route that bypasses its chain (e.g. dug
    // from above). Construction starts only once the first room
    // (single_room_done) is dug.
    if (selected_room->status != room_status::dig)
    {
        // Already dug (or finished): advance to the next room. If a
        // new room is now being dug, skip chain monitoring for it
        // this update; construction of dug rooms still runs below.
        dig_next_room(out);
        if (!selected_room || selected_room->status != room_status::dig)
        {
            if (single_room_done)
            {
                ensure_manager(out);
                progress_construction(out);
                assign(out);
            }
            return;
        }
    }
    std::vector<room *> chain;
    std::set<room *> seen;
    collect_access_chain(selected_room, chain, seen);
    bool all_dug = true;
    for (room *r : chain)
    {
        if (r->status != room_status::dig)
        {
            continue;
        }
        std::ostringstream reason;
        if (!r->is_dug(reason))
        {
            all_dug = false;
            break;
        }
    }
    if (all_dug)
    {
        mark_chain_dug(chain);
        if (!single_room_done)
        {
            single_room_done = true;
            ai.debug(out, "single room dug: " + AI::describe_room(selected_room));
        }
        else
        {
            ai.debug(out, "room dug: " + AI::describe_room(selected_room));
        }
        // Advance to the next room in dig_order, then let
        // construction progress below.
        dig_next_room(out);
    }
    else
    {
        // Postings for this chain may sit unclaimed while dwarves
        // cycle through desire jobs; force one assignment per
        // update (throttled by kUpdateIntervalTicks).
        assign_dig_jobs(out);
        // Designations can be cancelled (damp stone, cave-in), and
        // a designation DF checked before the access chain opened
        // may never generate a job: DF only re-evaluates a block
        // when dsgn_check_cooldown expires, which nothing resets
        // for an already-designated tile (region56: a staircase
        // sat designated with 9 designations and no Dig jobs for
        // 40k+ ticks). Re-running room::dig() every update is
        // safe: it only touches wall/tree tiles, and AI::dig_tile
        // returns early when a job already exists at the tile.
        for (room *r : chain)
        {
            if (r->status == room_status::dig)
            {
                if (has_undesignated_wall(r))
                {
                    ai.debug(out, "re-designating cancelled dig square in " + AI::describe_room(r));
                }
                r->dig();
            }
        }
    }

    if (single_room_done)
    {
        ensure_manager(out);
        progress_construction(out);
        assign(out);
    }
}

bool Plan::dig_next_room(color_ostream & out)
{
    if (!setup_done || layout_rejected || dig_order.empty())
    {
        return false;
    }
    // Skip rooms already dug/finished or already designated; this
    // also makes dig_next_room() safe to call after each completion.
    while (dig_next < dig_order.size())
    {
        room *r = dig_order[dig_next++];
        if (r == fort_entrance || r->outdoor || r->type == room_type::corridor ||
            r->status != room_status::plan || r->queue_dig)
        {
            continue;
        }
        // A physically dug chain needs no validation: replicated
        // dormitory rooms over one excavated bbox may carry flow on
        // a tile, but promoting them is safe (region53: 36 copies
        // were validate-skipped while one wall tile was flow-worn,
        // then never revisited).
        std::vector<room *> chain;
        std::set<room *> seen;
        collect_access_chain(r, chain, seen);
        bool chain_dug = true;
        for (room *c : chain)
        {
            std::ostringstream reason;
            if (!c->is_dug(reason))
            {
                chain_dug = false;
                break;
            }
        }
        if (chain_dug)
        {
            mark_chain_dug(chain);
            // r itself may still be `plan` (physically dug without ever
            // being designated, e.g. replicated dormitory rooms over
            // one excavated bbox); dig_next has already consumed it,
            // so promote it here or it is never selected again.
            r->status = room_status::dug;
            if (!single_room_done)
            {
                single_room_done = true;
                ai.debug(out, "single room already dug: " + AI::describe_room(r));
            }
            return dig_next_room(out);
        }
        if (!validate_room(out, r))
        {
            // Skip only this room (dig_next already advanced past it)
            // and continue with the next candidate. A single wet or
            // otherwise unusable room must not reject the whole
            // layout: water can flow into a tile after placement
            // (region52: a bedroom tile at z=155 had flow_size > 0 at
            // tick 49k and the fort stopped entirely).
            ai.debug(out, "skipping invalid room " + AI::describe_room(r) + ": " + blocked_reason);
            continue;
        }
        selected_room = r;
        for (room *c : chain)
        {
            if (c->status != room_status::plan || c->queue_dig)
            {
                continue;
            }
            c->queue_dig = true;
            c->status = room_status::dig;
            c->dig();
        }
        ai.debug(out, "digging room: " + AI::describe_room(r));
        return true;
    }
    // Fallback: a corridor with no descendant room is never selected
    // by the loop above (corridors are only dug as part of a chain),
    // so dig any remaining plan-status corridor directly, designating
    // its access chain first.
    for (room *r : dig_order)
    {
        if (r == fort_entrance || r->outdoor || r->type != room_type::corridor ||
            r->status != room_status::plan || r->queue_dig)
        {
            continue;
        }
        std::vector<room *> chain;
        std::set<room *> seen;
        collect_access_chain(r, chain, seen);
        for (room *c : chain)
        {
            if (c->status != room_status::plan || c->queue_dig)
            {
                continue;
            }
            c->queue_dig = true;
            c->status = room_status::dig;
            c->dig();
        }
        selected_room = r;
        ai.debug(out, "digging room: " + AI::describe_room(r));
        return true;
    }
    return false;
}

namespace
{
int32_t max_norm_distance(df::coord a, df::coord b)
{
    int32_t dx = std::abs(int32_t(a.x) - int32_t(b.x));
    int32_t dy = std::abs(int32_t(a.y) - int32_t(b.y));
    int32_t dz = std::abs(int32_t(a.z) - int32_t(b.z));
    return std::max(dx, std::max(dy, dz));
}
} // namespace

void Plan::assign_dig_jobs(color_ostream & out)
{
    if (!selected_room || !world)
    {
        return;
    }
    std::vector<room *> chain;
    std::set<room *> seen;
    collect_access_chain(selected_room, chain, seen);

    // First genuinely unclaimed posting inside the chain: a MINING
    // Digging job (Dig, stairs, ramps, channels) or a WOODCUTTING
    // Gathering job (FellTree, for tree tiles blocking a room).
    // posting_index != -1 alone does not prove a job is unclaimed:
    // addWorker() does not check for an existing UNIT_WORKER ref, so
    // a claimed-but-posted job would get a duplicate worker. Skip
    // suspended / item_lost jobs (vanilla will not claim them) and
    // other Digging-class jobs such as CarveFortification (CUT_STONE).
    // Job pos z is the tile above the wall for downward stairs/ramps,
    // hence max.z + 1. FellTree postings in the chain otherwise sit
    // unclaimed for thousands of ticks (region39: dug stuck at 0/58
    // with idle CUTWOOD dwarves), so force them like dig jobs.
    df::job *target = nullptr;
    auto target_labor = unit_labor::MINE;
    for (auto job : world->jobs.list)
    {
        if (!job || job->posting_index == -1 ||
            job->flags.bits.suspend || job->flags.bits.item_lost)
        {
            continue;
        }
        bool is_mine = ENUM_ATTR(job_type, type, job->job_type) == job_type_class::Digging &&
                       ENUM_ATTR(job_type, skill, job->job_type) == job_skill::MINING;
        bool is_fell = ENUM_ATTR(job_type, type, job->job_type) == job_type_class::Gathering &&
                       ENUM_ATTR(job_type, skill, job->job_type) == job_skill::WOODCUTTING;
        if (!is_mine && !is_fell)
        {
            continue;
        }
        bool has_worker = false;
        for (auto ref : job->general_refs)
        {
            if (ref && ref->getType() == general_ref_type::UNIT_WORKER)
            {
                has_worker = true;
                break;
            }
        }
        if (has_worker)
        {
            continue;
        }
        for (room *r : chain)
        {
            // min.z - 1: a tree base sits one level below the room.
            bool in_rect = job->pos.x >= r->min.x && job->pos.x <= r->max.x &&
                           job->pos.y >= r->min.y && job->pos.y <= r->max.y &&
                           job->pos.z >= r->min.z - 1 && job->pos.z <= r->max.z + 1;
            // Layout tiles may sit one step outside min..max (e.g.
            // a door at max.x+1); room::dig() designates those too.
            bool in_layout = false;
            if (!in_rect)
            {
                for (auto *f : r->layout)
                {
                    if (f->dig != tile_dig_designation::No && r->min + f->pos == job->pos)
                    {
                        in_layout = true;
                        break;
                    }
                }
            }
            if (in_rect || in_layout)
            {
                target = job;
                target_labor = is_fell ? unit_labor::CUTWOOD : unit_labor::MINE;
                break;
            }
        }
        if (target)
        {
            break;
        }
    }
    if (!target)
    {
        return;
    }

    df::unit *best = nullptr;
    int32_t best_dist = 0;
    for (auto u : world->units.active)
    {
        // No pickaxe-in-inventory requirement: Population grants
        // MINE only to dwarves without CUTWOOD, so they are free
        // to fetch a pickaxe for the job. (Requiring a carried
        // pickaxe made this never fire: embarking dwarves arrive
        // carrying axes, with pickaxes loose on the ground.)
        if (!u || !Units::isCitizen(u) || Units::isBaby(u) || !Units::isActive(u) ||
            u->job.current_job || !u->status.labors[target_labor])
        {
            continue;
        }
        int32_t dist = max_norm_distance(u->pos, target->pos);
        if (!best || dist < best_dist)
        {
            best = u;
            best_dist = dist;
        }
    }
    if (!best)
    {
        return;
    }
    if (Job::addWorker(target, best))
    {
        ai.debug(out, "assigned dig job at (" + std::to_string(target->pos.x) + ", " +
                          std::to_string(target->pos.y) + ", " +
                          std::to_string(target->pos.z) + ") to unit " +
                          std::to_string(best->id));
    }
}

void Plan::progress_construction(color_ostream & out)
{
    // 1. Retire queued work that is now verified complete by build
    //    stage (queued != completed: a building counts only when
    //    getBuildStage() == getMaxBuildStage()).
    for (auto it = queued_construction.begin(); it != queued_construction.end();)
    {
        if (construction_complete(*it))
        {
            it = queued_construction.erase(it);
        }
        else
        {
            ++it;
        }
    }
    for (auto it = queued_furniture.begin(); it != queued_furniture.end();)
    {
        df::building *bld = df::building::find((*it)->bld_id);
        if (!bld)
        {
            // The queued building vanished (e.g. its construction was
            // cancelled and DF removed it). Forget the stale id so
            // furnish_room() re-queues the furniture instead of
            // leaving the slot permanently unbuilt.
            ai.debug(out, "queued furniture building vanished: " + AI::describe_furniture(*it));
            (*it)->bld_id = -1;
            it = queued_furniture.erase(it);
        }
        else if (bld->getBuildStage() == bld->getMaxBuildStage())
        {
            it = queued_furniture.erase(it);
        }
        else
        {
            ++it;
        }
    }
    blocked_construction_count = 0;
    // Outdoor trade depots need no digging: their tiles are open
    // surface at placement, so promote a depot whose footprint is
    // clear of trees and walls to dug and let section 2 build it.
    // Other outdoor rooms stay out of construction as before.
    for (room *r : rooms_and_corridors)
    {
        if (r && r->outdoor && r->type == room_type::tradedepot && r->status == room_status::plan)
        {
            std::ostringstream reason;
            if (r->is_dug(reason))
            {
                r->status = room_status::dug;
            }
        }
    }
    // 2. Queue primary buildings for dug rooms that have none yet.
    for (room *r : rooms_and_corridors)
    {
        // A finished room whose furniture building vanished must be
        // re-furnished; demote it so the dug-room path below retries.
        if (r->status == room_status::finished && !furniture_complete(r))
        {
            r->status = room_status::dug;
        }
        if (r->status != room_status::dug || r == fort_entrance ||
            (r->outdoor && r->type != room_type::tradedepot) ||
            r->type == room_type::corridor || queued_construction.count(r))
        {
            continue;
        }
        // A farmplot is planted when its building has any
        // plant_id[0..3] >= 0. Re-evaluated on each call so the
        // finished gate below sees planting done by either
        // planting attempt in this iteration.
        auto farmplot_planted = [&]() -> bool
        {
            if (r->type != room_type::farmplot)
            {
                return true;
            }
            auto *farmplot = virtual_cast<df::building_farmplotst>(r->dfbuilding());
            if (!farmplot)
            {
                return false;
            }
            for (int32_t season = 0; season < 4; ++season)
            {
                if (farmplot->plant_id[season] >= 0)
                {
                    return true;
                }
            }
            return false;
        };
        // Attempt planting before the early continue below: a
        // farmplot whose layout has no furniture is
        // furniture_complete() trivially, so that continue would
        // otherwise skip planting forever.
        if (r->type == room_type::farmplot && construction_complete(r))
        {
            ai.stocks.farmplot(out, r);
        }
        bool has_primary = r->type == room_type::stockpile || r->type == room_type::workshop ||
                           r->type == room_type::furnace || r->type == room_type::farmplot ||
                           r->type == room_type::tradedepot;
        // Farmplots fall through instead of taking this continue so
        // the planted-gated finished transition below is reachable;
        // non-farmplot rooms keep the previous behaviour exactly.
        if (has_primary && r->type != room_type::farmplot && construction_complete(r) && furniture_complete(r))
        {
            continue;
        }
        // Rebuild when never queued or when the building vanished
        // (construct_room resets a stale bld_id itself).
        if (has_primary && (r->bld_id == -1 || !df::building::find(r->bld_id)))
        {
            std::ostringstream reason;
            if (!construct_room(out, r, reason))
            {
                blocked_construction_count++;
                ai.debug(out, "construction blocked for " + AI::describe_room(r) + ": " + reason.str());
                continue;
            }
            queued_construction.insert(r);
        }
        // Primary building queued/built: attempt furniture and
        // farm planting. Furnish again on later updates until all
        // slots are complete (materials may arrive later).
        furnish_room(out, r);
        if (r->type == room_type::farmplot && construction_complete(r))
        {
            ai.stocks.farmplot(out, r);
        }
        // A farmplot is not finished until planted; keeping it dug
        // retries planting on the next throttled update.
        if (construction_complete(r) && furniture_complete(r) && farmplot_planted())
        {
            r->status = room_status::finished;
        }
    }
}

void Plan::collect_access_chain(room *r, std::vector<room *> & chain, std::set<room *> & seen) const
{
    if (!r || !seen.insert(r).second)
    {
        return;
    }
    chain.push_back(r);
    for (room *ap : r->accesspath)
    {
        collect_access_chain(ap, chain, seen);
    }
}

void Plan::mark_chain_dug(const std::vector<room *> & chain) const
{
    for (room *r : chain)
    {
        if (r->status == room_status::dig)
        {
            r->status = room_status::dug;
        }
    }
}

bool Plan::has_undesignated_wall(room *r) const
{
    for (int16_t x = r->min.x; x <= r->max.x; x++)
    {
        for (int16_t y = r->min.y; y <= r->max.y; y++)
        {
            for (int16_t z = r->min.z; z <= r->max.z; z++)
            {
                df::coord t(x, y, z);
                if (!Maps::isValidTilePos(t.x, t.y, t.z))
                {
                    continue;
                }
                df::tiletype *tt = Maps::getTileType(t);
                // Tree tiles block the room until the tree falls;
                // dig_tile() redirects a trunk to its base.
                if (!tt || (ENUM_ATTR(tiletype, shape, *tt) != tiletype_shape::WALL &&
                            ENUM_ATTR(tiletype, material, *tt) != tiletype_material::TREE))
                {
                    continue;
                }
                // A wall left intentionally by layout furniture
                // (dig == No) must stay undesignated.
                bool keep_wall = false;
                for (auto *f : r->layout)
                {
                    if (r->min + f->pos == t && f->dig == tile_dig_designation::No)
                    {
                        keep_wall = true;
                        break;
                    }
                }
                if (keep_wall)
                {
                    continue;
                }
                df::tile_designation *des = Maps::getTileDesignation(t);
                if (des && des->bits.dig == tile_dig_designation::No)
                {
                    return true;
                }
            }
        }
    }
    // Layout furniture may sit one tile outside min..max (e.g. a door
    // at max.x+1); room::dig() designates those too, so a cancelled
    // designation there must also be detected here.
    for (auto *f : r->layout)
    {
        if (f->dig == tile_dig_designation::No)
        {
            continue;
        }
        df::coord t = r->min + f->pos;
        if (!Maps::isValidTilePos(t.x, t.y, t.z))
        {
            continue;
        }
        df::tiletype *tt = Maps::getTileType(t);
        if (!tt || ENUM_ATTR(tiletype, shape, *tt) != tiletype_shape::WALL)
        {
            continue;
        }
        df::tile_designation *des = Maps::getTileDesignation(t);
        if (des && des->bits.dig == tile_dig_designation::No)
        {
            return true;
        }
    }
    return false;
}

bool Plan::validate_room(color_ostream & out, room *r)
{
    // Placement (PlanSetup::can_add_room) already checked the site, but
    // re-check the one room we are about to dig: in bounds, a tiletype
    // on every tile, and no water. Reject without digging on failure.
    for (int16_t x = r->min.x; x <= r->max.x; x++)
    {
        for (int16_t y = r->min.y; y <= r->max.y; y++)
        {
            for (int16_t z = r->min.z; z <= r->max.z; z++)
            {
                df::coord t(x, y, z);
                if (!Maps::isValidTilePos(t.x, t.y, t.z) || !Maps::getTileType(t))
                {
                    blocked_reason = "selected room tile (" + std::to_string(t.x) + ", " + std::to_string(t.y) + ", " + std::to_string(t.z) + ") is outside the map";
                    return false;
                }
                df::tile_designation *des = Maps::getTileDesignation(t);
                // Flow on a wall tile is water seeping through a crack;
                // the tile is still diggable. Only open (non-wall)
                // tiles with flowing water block the room.
                if (des && des->bits.flow_size > 0 && ENUM_ATTR(tiletype, shape, *Maps::getTileType(t)) != tiletype_shape::WALL)
                {
                    blocked_reason = "selected room tile (" + std::to_string(t.x) + ", " + std::to_string(t.y) + ", " + std::to_string(t.z) + ") is flowing water";
                    return false;
                }
                auto tm = ENUM_ATTR(tiletype, material, *Maps::getTileType(t));
                if (tm == tiletype_material::POOL || tm == tiletype_material::RIVER || tm == tiletype_material::BROOK)
                {
                    blocked_reason = "selected room tile (" + std::to_string(t.x) + ", " + std::to_string(t.y) + ", " + std::to_string(t.z) + ") is water";
                    return false;
                }
            }
        }
    }
    (void)out;
    return true;
}

bool Plan::select_and_dig(color_ostream & out)
{
    if (!setup_done || selected_room || single_room_done || layout_rejected)
    {
        return single_room_done;
    }
    if (!fort_entrance || rooms_and_corridors.empty() || dig_order.empty())
    {
        blocked_reason = "no fort entrance in selected layout";
        layout_rejected = true;
        return false;
    }
    if (!dig_next_room(out))
    {
        if (!layout_rejected)
        {
            blocked_reason = "selected layout has no reachable indoor room";
            layout_rejected = true;
            ai.debug(out, "blocked: " + blocked_reason);
        }
        return false;
    }
    return true;
}
