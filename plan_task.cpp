#include "ai.h"
#include "debug.h"
#include "plan.h"

#include "modules/Maps.h"

#include "df/global_objects.h"
#include "df/tile_designation.h"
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

    if (!setup_done || single_room_done || layout_rejected)
    {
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

    // Monitor the one designated room. Completion requires the whole
    // access chain dug, not just the target: the target can open up
    // through a route that bypasses its chain (e.g. dug from above).
    if (selected_room->status != room_status::dig)
    {
        return;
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
        selected_room->status = room_status::dug;
        single_room_done = true;
        ai.debug(out, "single room dug: " + AI::describe_room(selected_room));
        return;
    }

    // Designations can be cancelled (damp stone, cave-in). Only restore
    // a cancelled designation on a tile that is still a wall; never
    // re-designate a tile that is already dug or still designated.
    for (room *r : chain)
    {
        if (r->status == room_status::dig && has_undesignated_wall(r))
        {
            ai.debug(out, "re-designating cancelled dig square in " + AI::describe_room(r));
            r->dig();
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
                if (!tt || ENUM_ATTR(tiletype, shape, *tt) != tiletype_shape::WALL)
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
                if (des && des->bits.flow_size > 0)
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
    if (!fort_entrance || rooms_and_corridors.empty())
    {
        blocked_reason = "no fort entrance in selected layout";
        layout_rejected = true;
        return false;
    }

    // Breadth-first from the entrance over the reverse of accesspath.
    // accesspath points child -> parent (PlanSetup::add appends the
    // parent to each new room), so following it forward from the
    // entrance reaches only the entrance itself.
    std::map<room *, std::vector<room *>> children;
    for (room *r : rooms_and_corridors)
    {
        for (room *parent : r->accesspath)
        {
            children[parent].push_back(r);
        }
    }
    std::vector<room *> order;
    std::set<room *> visited;
    std::vector<room *> queue;
    queue.push_back(fort_entrance);
    visited.insert(fort_entrance);
    while (!queue.empty())
    {
        room *r = queue.front();
        queue.erase(queue.begin());
        order.push_back(r);
        for (room *child : children[r])
        {
            if (child && visited.insert(child).second)
            {
                queue.push_back(child);
            }
        }
    }

    room *candidate = nullptr;
    for (room *r : order)
    {
        if (r == fort_entrance || r->outdoor || r->type == room_type::corridor || r->status != room_status::plan)
        {
            continue;
        }
        candidate = r;
        break;
    }
    if (!candidate)
    {
        blocked_reason = "selected layout has no reachable indoor room";
        layout_rejected = true;
        ai.debug(out, "blocked: " + blocked_reason);
        return false;
    }
    if (!validate_room(out, candidate))
    {
        layout_rejected = true;
        ai.debug(out, "blocked: " + blocked_reason);
        return false;
    }

    selected_room = candidate;

    // "Already open" requires the whole access chain dug, not just the
    // candidate: it may be open via a route that bypasses its chain.
    std::vector<room *> chain;
    std::set<room *> seen;
    collect_access_chain(selected_room, chain, seen);
    bool chain_dug = true;
    for (room *r : chain)
    {
        std::ostringstream reason;
        if (!r->is_dug(reason))
        {
            chain_dug = false;
            break;
        }
    }
    if (chain_dug)
    {
        selected_room->status = room_status::dug;
        single_room_done = true;
        ai.debug(out, "single room already dug: " + AI::describe_room(selected_room));
        return true;
    }

    // Designate the room and its access chain exactly once. Rooms that
    // are already past `plan` (or already queue_dig) are skipped, so
    // repeated updates cannot duplicate designations.
    for (room *r : chain)
    {
        if (r->status != room_status::plan || r->queue_dig)
        {
            continue;
        }
        r->queue_dig = true;
        r->status = room_status::dig;
        r->dig();
    }
    ai.debug(out, "digging single room: " + AI::describe_room(selected_room));
    return true;
}
