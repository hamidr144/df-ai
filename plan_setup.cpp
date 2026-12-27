#include "ai.h"
#include "plan_setup.h"
#include "plan.h"
#include "blueprint.h"
#include "debug.h"

#include "modules/Maps.h"

#include "df/global_objects.h"
#include "df/tile_designation.h"
#include "df/world.h"

REQUIRE_GLOBAL(world);

PlanSetup::PlanSetup(AI & ai) :
    ai(ai),
    next_noblesuite(0),
    quieter_count(0),
    layout(),
    rooms(),
    blocked_reason(),
    selected_plan(),
    room_connect(),
    corridor(),
    interior(),
    no_room(),
    no_corridor()
{
}

PlanSetup::~PlanSetup()
{
    clear();
}

bool PlanSetup::Run(color_ostream & out)
{
    // Synchronous and map-API only: no viewscreen, no synthetic input,
    // no pause/camera control, no dfplex/ExclusiveCallback. If the map
    // is not loaded there is nothing to place a layout on; report the
    // block instead of faking progress.
    if (!Core::getInstance().isMapLoaded() || !world)
    {
        blocked_reason = !world ? "world is not loaded" : "no map is loaded";
        return false;
    }

    Log(out, "Reading blueprints...");
    blueprints_t blueprints(out);
    if (!blueprints.is_valid)
    {
        blocked_reason = "blueprints are invalid";
        Log(out, "Failed to build blueprint.");
        return false;
    }

    if (build_from_blueprint(blueprints))
    {
        Log(out, "Layout selected: " + selected_plan);
        Log(out, "Planning complete!");
        return true;
    }

    Log(out, "Failed to build blueprint.");
    return false;
}

void PlanSetup::Log(color_ostream & out, const std::string & message)
{
    ai.debug(out, "[Setup] " + message);
    out << "[Setup] " << message << std::endl;
    log.push_back(std::make_pair(message, true));
    quieter_count = 0;
}

void PlanSetup::LogQuiet(const std::string & message, bool quieter)
{
    int count = 5;
    for (auto it = log.rbegin(); it != log.rend(); it++)
    {
        if (it->second)
        {
            break;
        }
        count--;

        if (count <= 0)
        {
            log.erase(std::next(it).base());
            break;
        }
    }
    log.push_back(std::make_pair(message, false));
    if (quieter)
    {
        quieter_count++;
        if (quieter_count < 3)
        {
            return;
        }
    }
    quieter_count = 0;
}

bool PlanSetup::build_from_blueprint(const blueprints_t & blueprints)
{
    std::vector<const blueprint_plan_template *> templates;
    for (auto & bp : blueprints.plans)
    {
        templates.push_back(bp.second);
    }

    std::shuffle(templates.begin(), templates.end(), ai.rng);

    for (size_t i = 0; i < templates.size(); i++)
    {
        const blueprint_plan_template & plan = *templates.at(i);
        // Bound retries: each build_single() does real map scans, and
        // Plan::update() itself retries layout selection up to
        // kMaxSetupAttempts times with a longer interval.
        size_t retries = plan.max_retries > 5 ? 5 : plan.max_retries;
        for (size_t attempt = 0; attempt < retries; attempt++)
        {
            DFAI_DEBUG(blueprint, 1, "Trying plan " << plan.name << " (attempt " << (attempt + 1) << " of " << retries << ")");
            if (build_single(blueprints, plan))
            {
                selected_plan = plan.name;
                DFAI_DEBUG(blueprint, 1, "Successfully created a blueprint using plan: " << plan.name);
                return true;
            }
            DFAI_DEBUG(blueprint, 1, "Plan failed. Resetting.");
            clear();
        }
    }

    blocked_reason = "no valid blueprint layout could be placed on this site";
    DFAI_DEBUG(blueprint, 1, "Ran out of plans. Failed to create a blueprint.");
    return false;
}

bool PlanSetup::depot_tiles_clear(const room_blueprint & rb, df::coord pos) const
{
    for (auto *r : rb.rooms)
    {
        if (!r)
        {
            continue;
        }
        for (df::coord t = r->min; t.x <= r->max.x; t.x++)
        {
            for (t.y = r->min.y; t.y <= r->max.y; t.y++)
            {
                for (t.z = r->min.z; t.z <= r->max.z; t.z++)
                {
                    df::coord at = pos + t;
                    if (!Maps::isValidTilePos(at.x, at.y, at.z))
                    {
                        return false;
                    }
                    df::tiletype *tt = Maps::getTileType(at);
                    if (!tt)
                    {
                        return false;
                    }
                    if (ENUM_ATTR(tiletype, material, *tt) == tiletype_material::TREE ||
                        ENUM_ATTR(tiletype, material, *tt) == tiletype_material::POOL ||
                        ENUM_ATTR(tiletype, material, *tt) == tiletype_material::RIVER ||
                        ENUM_ATTR(tiletype, material, *tt) == tiletype_material::BROOK ||
                        ENUM_ATTR(tiletype, shape, *tt) == tiletype_shape::WALL)
                    {
                        return false;
                    }
                    if (Maps::getTileDesignation(at)->bits.flow_size > 0)
                    {
                        return false;
                    }
                }
            }
        }
    }
    return true;
}

bool PlanSetup::build_single(const blueprints_t & blueprints, const blueprint_plan_template & plan)
{
    std::map<std::string, size_t> counts;
    std::map<std::string, std::map<std::string, size_t>> instance_counts;

    // 1. The start blueprint (fortress entrance / outdoor stairs).
    //    Try candidates until one is placed or the failure budget is
    //    exhausted; placement itself is validated by can_add_room().
    bool start_placed = false;
    size_t failures = 0;
    while (!start_placed && failures < plan.max_failures)
    {
        std::vector<const room_blueprint *> available;
        find_available_blueprints_start(available, counts, instance_counts, blueprints, plan);
        if (available.empty())
        {
            break;
        }
        std::shuffle(available.begin(), available.end(), ai.rng);
        for (auto *rb : available)
        {
            if (try_add_room_start(*rb, counts, instance_counts, plan))
            {
                start_placed = true;
                break;
            }
            if (++failures >= plan.max_failures)
            {
                break;
            }
        }
    }
    if (!start_placed || rooms.empty())
    {
        DFAI_DEBUG(blueprint, 1, "No rooms placed by initial phase. Cannot continue building.");
        return false;
    }

    // 2. One connected blueprint, if the start alone yields no indoor
    //    (non-corridor) room to designate. Keep trying until such a
    //    room exists or the failure budget runs out; Plan::select_and_dig()
    //    re-checks reachability/suitability and rejects without digging
    //    if nothing suitable was placed.
    auto has_indoor_room = [&]() -> bool
    {
        for (auto *r : rooms)
        {
            if (r && !r->outdoor && r->type != room_type::corridor)
            {
                return true;
            }
        }
        return false;
    };
    if (!has_indoor_room())
    {
        // Bounded rounds: successes that add only corridors must not
        // loop forever, so count rounds as well as failures.
        size_t connect_failures = 0;
        for (size_t round = 0; round < 20 && !has_indoor_room() && connect_failures < plan.max_failures; round++)
        {
            std::vector<const room_blueprint *> available;
            find_available_blueprints_connect(available, counts, instance_counts, blueprints, plan);
            if (available.empty())
            {
                break;
            }
            std::shuffle(available.begin(), available.end(), ai.rng);
            for (auto *rb : available)
            {
                if (try_add_room_connect(*rb, counts, instance_counts, plan))
                {
                    break;
                }
                if (++connect_failures >= plan.max_failures)
                {
                    break;
                }
            }
        }
    }

    auto has_farmplot = [&]() -> bool
    {
        for (auto *r : rooms)
        {
            if (r && r->type == room_type::farmplot)
            {
                return true;
            }
        }
        return false;
    };

    // 3. Corridors and one connected indoor farmplot, merged, if no
    //    farmplot was placed yet. Best-effort only: construction and
    //    planting already handle farmplots, but a farm that cannot be
    //    connected must not reject an otherwise valid layout.
    //    Farm blueprints connect only through exits that corridor
    //    templates expose, and can_add_room() requires solid rock
    //    above an indoor room, so a farm may only be placeable from
    //    a corridor on the second underground level or deeper. Try a
    //    farm after each corridor instead of placing a single
    //    corridor and hoping it is deep enough. The corridor cap is
    //    8 (not 4 as in the bedroom/workshop phases): farmplots also
    //    require soil floors, and soil pockets are rarer than exits,
    //    so more corridors are needed to find a placeable farm
    //    (region49 placed no farmplot with a cap of 4).
    if (!has_farmplot())
    {
        size_t corridors_added = 0;
        size_t merged_failures = 0;
        for (size_t round = 0; round < 40 && !has_farmplot() && merged_failures < plan.max_failures; round++)
        {
            bool progress = false;

            if (corridors_added < 8)
            {
                std::vector<const room_blueprint *> available;
                find_available_blueprints_corridor(available, counts, instance_counts, blueprints, plan);
                if (!available.empty())
                {
                    std::shuffle(available.begin(), available.end(), ai.rng);
                    for (auto *rb : available)
                    {
                        if (try_add_room_connect(*rb, counts, instance_counts, plan))
                        {
                            corridors_added++;
                            progress = true;
                            break;
                        }
                        if (++merged_failures >= plan.max_failures)
                        {
                            break;
                        }
                    }
                }
            }

            std::vector<const room_blueprint *> available;
            find_available_blueprints_farm(available, counts, instance_counts, blueprints, plan);
            if (!available.empty())
            {
                std::shuffle(available.begin(), available.end(), ai.rng);
                for (auto *rb : available)
                {
                    if (try_add_room_connect(*rb, counts, instance_counts, plan))
                    {
                        progress = true;
                        break;
                    }
                    if (++merged_failures >= plan.max_failures)
                    {
                        break;
                    }
                }
            }

            if (has_farmplot())
            {
                break;
            }
            if (!progress)
            {
                // No room was added: connectors and candidates are
                // unchanged, so another round would repeat this one.
                break;
            }
        }
        if (!has_farmplot())
        {
            DFAI_DEBUG(blueprint, 1, "No indoor farmplot could be placed; continuing without a farm.");
        }
    }

    // 3b. Outdoor farm fallback, if still no farmplot: indoor farms
    //     need SoilWall one level below a corridor, and soil strata
    //     are rare enough that regions 49/50 placed none even with 8
    //     corridors. Surface soil floors are common, so try the
    //     generic01_outdoor_farm blueprints at random surface points
    //     (can_add_room enforces the soil requirement). Still
    //     best-effort: the layout is never rejected for lack of a farm.
    if (!has_farmplot())
    {
        std::vector<const room_blueprint *> available;
        find_available_blueprints_outdoor_farm(available, counts, instance_counts, blueprints, plan);
        if (!available.empty())
        {
            size_t failures = 0;
            while (!has_farmplot() && failures < plan.max_failures)
            {
                int16_t x = std::uniform_int_distribution<int16_t>(2, world->map.x_count - 3)(ai.rng);
                int16_t y = std::uniform_int_distribution<int16_t>(2, world->map.y_count - 3)(ai.rng);
                std::shuffle(available.begin(), available.end(), ai.rng);
                for (auto *rb : available)
                {
                    if (try_add_room_outdoor_shared(*rb, counts, instance_counts, plan, x, y))
                    {
                        break;
                    }
                    if (++failures >= plan.max_failures)
                    {
                        break;
                    }
                }
            }
            if (!has_farmplot())
            {
                DFAI_DEBUG(blueprint, 1, "No outdoor farmplot could be placed either; continuing without a farm.");
            }
        }
    }

    // 4. Bedrooms, best-effort: without a bedroom room the layout has no
    //    bed furniture, so beds are built as free items but never placed.
    //    Place a bedroom cluster (generic01_bedrooms / generic01_dormitory)
    //    from a corridor exit, then fill its bedroom exits, trying a
    //    corridor first each round to expose new exits (capped at 4,
    //    as in the farmplot phase). Aim for at least 4 bedroom rooms
    //    (the stock goal for beds); a failure here must not reject an
    //    otherwise valid layout.
    auto count_bedrooms = [&]() -> size_t
    {
        size_t n = 0;
        for (auto *r : rooms)
        {
            if (r && r->type == room_type::bedroom)
            {
                n++;
            }
        }
        return n;
    };
    if (count_bedrooms() < 4)
    {
        size_t bedrooms_added = 0;
        size_t bedroom_failures = 0;
        for (size_t round = 0; round < 20 && count_bedrooms() < 4 && bedroom_failures < plan.max_failures; round++)
        {
            bool progress = false;

            if (bedrooms_added < 4)
            {
                std::vector<const room_blueprint *> available;
                find_available_blueprints_corridor(available, counts, instance_counts, blueprints, plan);
                if (!available.empty())
                {
                    std::shuffle(available.begin(), available.end(), ai.rng);
                    for (auto *rb : available)
                    {
                        if (try_add_room_connect(*rb, counts, instance_counts, plan))
                        {
                            bedrooms_added++;
                            progress = true;
                            break;
                        }
                        if (++bedroom_failures >= plan.max_failures)
                        {
                            break;
                        }
                    }
                }
            }

            std::vector<const room_blueprint *> available;
            find_available_blueprints_bedrooms(available, counts, instance_counts, blueprints, plan);
            if (!available.empty())
            {
                std::shuffle(available.begin(), available.end(), ai.rng);
                for (auto *rb : available)
                {
                    if (try_add_room_connect(*rb, counts, instance_counts, plan))
                    {
                        progress = true;
                        break;
                    }
                    if (++bedroom_failures >= plan.max_failures)
                    {
                        break;
                    }
                }
            }

            available.clear();
            find_available_blueprints_bedroom(available, counts, instance_counts, blueprints, plan);
            if (!available.empty())
            {
                std::shuffle(available.begin(), available.end(), ai.rng);
                for (auto *rb : available)
                {
                    if (try_add_room_connect(*rb, counts, instance_counts, plan))
                    {
                        progress = true;
                        break;
                    }
                    if (++bedroom_failures >= plan.max_failures)
                    {
                        break;
                    }
                }
            }

            if (!progress)
            {
                // No room was added: connectors and candidates are
                // unchanged, so another round would repeat this one.
                break;
            }
        }
        if (count_bedrooms() == 0)
        {
            DFAI_DEBUG(blueprint, 1, "No bedroom could be placed; continuing without bedrooms.");
        }
    }

    // 5. Workshops, best-effort: a Still is required to brew drink
    //    (farm crops alone only ever filled food stocks), a
    //    Carpenters workshop makes the barrels brewing needs, and
    //    a Kitchen prepares meals from raw food. Place each wanted
    //    type from a corridor exit, trying a corridor first each
    //    round to expose new exits (capped at 4, as in the farmplot
    //    and bedroom phases). Failure must not reject an otherwise
    //    valid layout.
    auto count_workshop = [&](df::workshop_type wtype) -> size_t
    {
        size_t n = 0;
        for (auto *r : rooms)
        {
            if (r && r->type == room_type::workshop && r->workshop_type == wtype)
            {
                n++;
            }
        }
        return n;
    };
    for (df::workshop_type wtype : { workshop_type::Carpenters, workshop_type::Still, workshop_type::Kitchen })
    {
        if (count_workshop(wtype) > 0)
        {
            continue;
        }
        size_t corridors_added = 0;
        size_t workshop_failures = 0;
        for (size_t round = 0; round < 20 && count_workshop(wtype) == 0 && workshop_failures < plan.max_failures; round++)
        {
            bool progress = false;

            if (corridors_added < 4)
            {
                std::vector<const room_blueprint *> available;
                find_available_blueprints_corridor(available, counts, instance_counts, blueprints, plan);
                if (!available.empty())
                {
                    std::shuffle(available.begin(), available.end(), ai.rng);
                    for (auto *rb : available)
                    {
                        if (try_add_room_connect(*rb, counts, instance_counts, plan))
                        {
                            corridors_added++;
                            progress = true;
                            break;
                        }
                        if (++workshop_failures >= plan.max_failures)
                        {
                            break;
                        }
                    }
                }
            }

            std::vector<const room_blueprint *> available;
            find_available_blueprints_workshop(available, counts, instance_counts, blueprints, plan, wtype);
            if (!available.empty())
            {
                std::shuffle(available.begin(), available.end(), ai.rng);
                for (auto *rb : available)
                {
                    if (try_add_room_connect(*rb, counts, instance_counts, plan))
                    {
                        progress = true;
                        break;
                    }
                    if (++workshop_failures >= plan.max_failures)
                    {
                        break;
                    }
                }
            }

            if (!progress)
            {
                // No room was added: connectors and candidates are
                // unchanged, so another round would repeat this one.
                break;
            }
        }
        if (count_workshop(wtype) == 0)
        {
            DFAI_DEBUG(blueprint, 1, "No " << enum_item_key(wtype) << " workshop could be placed; continuing without one.");
        }
    }

    // 6. Trade depot, best-effort: one generic01_depot on open
    //    surface near the entrance, so a caravan has a reachable
    //    depot to arrive at and trade can mark goods there. The
    //    depot's 9x9 footprint must be clear (no trees or water)
    //    and away from the entrance area; failure does not reject
    //    an otherwise valid layout.
    if (!rooms.empty())
    {
        std::vector<const room_blueprint *> available;
        find_available_blueprints_depot(available, counts, instance_counts, blueprints, plan);
        if (!available.empty())
        {
            df::coord anchor = rooms.front()->min;
            size_t failures = 0;
            bool placed = false;
            while (!placed && failures < plan.max_failures)
            {
                // Count every random point tried, so a terrain
                // with no clear footprint still terminates.
                if (++failures >= plan.max_failures)
                {
                    break;
                }
                int16_t dx = std::uniform_int_distribution<int16_t>(-40, 40)(ai.rng);
                int16_t dy = std::uniform_int_distribution<int16_t>(-40, 40)(ai.rng);
                if (std::max(std::abs(dx), std::abs(dy)) < 8)
                {
                    continue;
                }
                int16_t x = anchor.x + dx;
                int16_t y = anchor.y + dy;
                if (x < 5 || y < 5 || x > world->map.x_count - 6 || y > world->map.y_count - 6)
                {
                    continue;
                }
                df::coord pos = Plan::surface_tile_at(x, y, true);
                if (!pos.isValid())
                {
                    continue;
                }
                std::shuffle(available.begin(), available.end(), ai.rng);
                for (auto *rb : available)
                {
                    if (!depot_tiles_clear(*rb, pos) || !try_add_room_outdoor_shared(*rb, counts, instance_counts, plan, x, y))
                    {
                        continue;
                    }
                    placed = true;
                    break;
                }
            }
            if (!placed)
            {
                DFAI_DEBUG(blueprint, 1, "No trade depot could be placed; continuing without one.");
            }
        }
    }

    DFAI_DEBUG(blueprint, 1, "Simplifying staircases...");
    handle_stairs_special();
    return !rooms.empty();
}

void PlanSetup::create_from_blueprint(room * & fort_entrance, std::vector<room *> & real_rooms_and_corridors) const
{
    // Single-room subset: no priorities, stock goals or military
    // limits are carried over (they belonged to the full AI stack).
    std::vector<furniture *> real_layout;

    for (auto f : layout)
    {
        real_layout.push_back(f ? new furniture() : nullptr);
    }
    for (auto r : rooms)
    {
        real_rooms_and_corridors.push_back(r ? new room(room_type::type(), df::coord(), df::coord()) : nullptr);
    }

    for (size_t i = 0; i < layout.size(); i++)
    {
        auto in = layout.at(i);
        auto out = real_layout.at(i);

        if (!in)
            continue;

        out->type = in->type;
        out->construction = in->construction;
        out->dig = in->dig;
        out->pos = in->pos;

        if (in->has_target)
        {
            out->target = real_layout.at(in->target);
        }
        else
        {
            out->target = nullptr;
        }

        out->has_users = in->has_users;
        out->ignore = in->ignore;
        out->makeroom = in->makeroom;
        out->internal = in->internal;

        out->comment = in->comment(in->context);
    }
    for (size_t i = 0; i < rooms.size(); i++)
    {
        auto in = rooms.at(i);
        auto out = real_rooms_and_corridors.at(i);

        if (!in)
            continue;

        out->type = in->type;

        out->corridor_type = in->corridor_type;
        out->farm_type = in->farm_type;
        out->stockpile_type = in->stockpile_type;
        out->nobleroom_type = in->nobleroom_type;
        out->outpost_type = in->outpost_type;
        out->location_type = in->location_type;
        out->cistern_type = in->cistern_type;
        out->workshop_type = in->workshop_type;
        out->furnace_type = in->furnace_type;

        out->raw_type = in->raw_type(in->context);

        out->comment = in->comment(in->context);

        out->min = in->min;
        out->max = in->max;

        for (auto ri : in->accesspath)
        {
            out->accesspath.push_back(real_rooms_and_corridors.at(ri));
        }
        for (auto fi : in->layout)
        {
            out->layout.push_back(real_layout.at(fi));
        }

        out->level = in->level;
        out->noblesuite = in->noblesuite;
        out->queue = in->queue;

        if (in->has_workshop)
        {
            out->workshop = real_rooms_and_corridors.at(in->workshop);
        }
        else
        {
            out->workshop = nullptr;
        }

        out->stock_disable = in->stock_disable;
        out->stock_specific1 = in->stock_specific1;
        out->stock_specific2 = in->stock_specific2;

        out->has_users = in->has_users;
        out->temporary = in->temporary;
        out->outdoor = in->outdoor;
        out->build_when_accessible = in->build_when_accessible;
        out->channel_enable = in->channel_enable;

        if (in->outdoor && !in->require_floor)
        {
            for (df::coord t = in->min; t.x <= in->max.x; t.x++)
            {
                for (t.y = in->min.y; t.y <= in->max.y; t.y++)
                {
                    int16_t z = Plan::surface_tile_at(t.x, t.y, true).z;
                    for (t.z = in->min.z; t.z <= in->max.z; t.z++)
                    {
                        bool has_layout = false;
                        for (auto f : out->layout)
                        {
                            if (in->min + f->pos == t)
                            {
                                has_layout = true;
                                break;
                            }
                        }
                        if (!has_layout && (t.z != z || !in->require_grass))
                        {
                            furniture *f = new furniture();
                            if (t.z == z)
                            {
                                f->construction = construction_type::Floor;
                            }
                            else
                            {
                                f->dig = tile_dig_designation::Channel;
                            }
                            f->pos = t - in->min;
                            out->layout.push_back(f);
                        }
                    }
                }
            }
        }
    }

    auto real_rooms_end = std::remove(real_rooms_and_corridors.begin(), real_rooms_and_corridors.end(), nullptr);
    real_rooms_and_corridors.erase(real_rooms_end, real_rooms_and_corridors.end());

    if (real_rooms_and_corridors.empty())
    {
        fort_entrance = nullptr;
        return;
    }

    fort_entrance = real_rooms_and_corridors.at(0);
    std::sort(real_rooms_and_corridors.begin(), real_rooms_and_corridors.end(), [fort_entrance](const room *a, const room *b) -> bool
    {
        if (b == fort_entrance)
        {
            return false;
        }
        if (a == fort_entrance)
        {
            return true;
        }
        df::coord da(fort_entrance->pos() - a->pos());
        df::coord db(fort_entrance->pos() - b->pos());
        df::coord da_abs(std::abs(da.x), std::abs(da.y), std::abs(da.z));
        df::coord db_abs(std::abs(db.x), std::abs(db.y), std::abs(db.z));
        if (da_abs.z != db_abs.z)
        {
            return da_abs.z < db_abs.z;
        }
        if (da.z != db.z)
        {
            return da.z < db.z;
        }
        if (da_abs.x != db_abs.x)
        {
            return da_abs.x < db_abs.x;
        }
        if (da.x != db.x)
        {
            return da.x < db.x;
        }
        if (da_abs.y != db_abs.y)
        {
            return da_abs.y < db_abs.y;
        }
        return da.y < db.y;
    });
}
