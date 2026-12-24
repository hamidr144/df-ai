#include "ai.h"
#include "plan.h"
#include "debug.h"
#include "plan_setup.h"

#include "modules/Maps.h"

#include "df/global_objects.h"
#include "df/tile_designation.h"
#include "df/world.h"

REQUIRE_GLOBAL(cur_year);
REQUIRE_GLOBAL(cur_year_tick);
REQUIRE_GLOBAL(world);

farm_allowed_materials_t::farm_allowed_materials_t()
{
    set.insert(tiletype_material::GRASS_DARK);
    set.insert(tiletype_material::GRASS_LIGHT);
    set.insert(tiletype_material::GRASS_DRY);
    set.insert(tiletype_material::GRASS_DEAD);
    set.insert(tiletype_material::SOIL);
    set.insert(tiletype_material::PLANT);
    set.insert(tiletype_material::TREE);
}

farm_allowed_materials_t farm_allowed_materials;

Plan::Plan(AI & ai) :
    ai(ai),
    rooms_and_corridors(),
    room_category(),
    room_by_z(),
    fort_entrance(nullptr),
    selected_room(nullptr),
    setup_done(false),
    single_room_done(false),
    layout_rejected(false),
    setup_attempts(0),
    last_update_tick(-1),
    last_setup_attempt_tick(-1),
    blocked_reason(),
    dig_order(),
    dig_next(0),
    queued_construction(),
    queued_furniture(),
    blocked_construction_count(0)
{
    categorize_all();
}

Plan::~Plan()
{
    for (auto it = rooms_and_corridors.begin(); it != rooms_and_corridors.end(); it++)
    {
        delete *it;
    }
}

command_result Plan::startup(color_ostream & out)
{
    if (!Core::getInstance().isMapLoaded())
    {
        return CR_FAILURE;
    }
    setup_blueprint(out);
    return CR_OK;
}

command_result Plan::onupdate_register(color_ostream &)
{
    // AI::update() drives Plan::update() directly (see ai.cpp); there
    // are no event callbacks in this build.
    return CR_OK;
}

command_result Plan::onupdate_unregister(color_ostream &)
{
    return CR_OK;
}

int64_t Plan::absolute_tick(int32_t year, int32_t yeartick)
{
    return int64_t(year) * int64_t(12 * 28 * 1200) + yeartick;
}

bool Plan::setup_blueprint(color_ostream & out)
{
    if (setup_done)
    {
        return true;
    }
    if (layout_rejected || setup_attempts >= kMaxSetupAttempts)
    {
        return false;
    }
    // Record the attempt before the map scan below so a blocked
    // setup is throttled and bounded like any other failed attempt.
    if (cur_year && cur_year_tick)
    {
        last_setup_attempt_tick = absolute_tick(*cur_year, *cur_year_tick);
    }
    setup_attempts++;

    // Never place a second layout over designations left by an
    // earlier enable (disable drops all plan state, but the dig
    // designations in DF itself survive). One map scan per setup
    // attempt is acceptable; it prevents duplicate layouts.
    if (world)
    {
        for (int32_t x = 0; x < world->map.x_count; x++)
        {
            for (int32_t y = 0; y < world->map.y_count; y++)
            {
                for (int32_t z = 0; z < world->map.z_count; z++)
                {
                    df::tile_designation *des = Maps::getTileDesignation(df::coord(int16_t(x), int16_t(y), int16_t(z)));
                    if (des && des->bits.dig != tile_dig_designation::No)
                    {
                        blocked_reason = "dig designations already present; refusing to place a second layout";
                        ai.debug(out, "blocked: " + blocked_reason);
                        return false;
                    }
                }
            }
        }
    }

    PlanSetup setup(ai);
    if (!setup.Run(out))
    {
        blocked_reason = setup.get_blocked_reason().empty()
            ? "no valid blueprint layout could be placed on this site"
            : setup.get_blocked_reason();
        ai.debug(out, "blocked: " + blocked_reason);
        return false;
    }

    // Convert into fresh rooms. Clear any previous attempt first so a
    // retry never leaves duplicate rooms behind.
    for (auto *r : rooms_and_corridors)
    {
        delete r;
    }
    rooms_and_corridors.clear();
    room_category.clear();
    room_by_z.clear();
    fort_entrance = nullptr;
    selected_room = nullptr;
    single_room_done = false;

    setup.create_from_blueprint(fort_entrance, rooms_and_corridors);
    if (!fort_entrance || rooms_and_corridors.empty())
    {
        blocked_reason = "blueprint layout produced no rooms";
        ai.debug(out, "blocked: " + blocked_reason);
        return false;
    }

    categorize_all();
    build_dig_order();
    setup_done = true;
    blocked_reason.clear();
    ai.debug(out, "layout selected: " + setup.get_selected_plan());
    // Designate the one reachable room now (startup path). Plan::update()
    // retries this only until a room is selected, then monitors it.
    select_and_dig(out);
    return true;
}

std::string Plan::status()
{
    std::ostringstream s;
    if (!setup_done)
    {
        s << "plan: no layout selected";
        if (!blocked_reason.empty())
        {
            s << " (blocked: " << blocked_reason << ")";
        }
        s << " [attempts " << setup_attempts << "/" << kMaxSetupAttempts << "]";
        return s.str();
    }
    if (layout_rejected)
    {
        s << "plan: layout rejected";
        if (!blocked_reason.empty())
        {
            s << " (blocked: " << blocked_reason << ")";
        }
        return s.str();
    }
    if (!selected_room)
    {
        s << "plan: layout selected (" << rooms_and_corridors.size() << " rooms), selecting one reachable room";
        return s.str();
    }
    int32_t dug = 0;
    int32_t built = 0;
    for (room *r : rooms_and_corridors)
    {
        if (r->status == room_status::dug || r->status == room_status::finished)
        {
            dug++;
            if (construction_complete(r) && furniture_complete(r))
            {
                built++;
            }
        }
    }
    s << "plan: digging: " << AI::describe_room(selected_room)
      << " (status " << selected_room->status << ")"
      << ", dug " << dug << "/" << rooms_and_corridors.size()
      << ", built " << built
      << ", queued construction " << queued_construction.size()
      << ", queued furniture " << queued_furniture.size();
    if (blocked_construction_count > 0)
    {
        s << ", construction blocked (" << blocked_construction_count << " rooms)";
    }
    return s.str();
}

void Plan::categorize_all()
{
    if (rooms_and_corridors.empty() || !fort_entrance)
    {
        room_category.clear();
        room_by_z.clear();
        return;
    }

    std::stable_sort(rooms_and_corridors.begin(), rooms_and_corridors.end(), [&](room *a, room *b) -> bool
        {
            if (a->outdoor != b->outdoor)
            {
                return a->outdoor;
            }

            if (a->outdoor)
            {
                auto base_pos = fort_entrance->pos();
                auto a_diff = a->pos() - base_pos;
                auto b_diff = b->pos() - base_pos;

                if (a_diff.x * a_diff.x + a_diff.y * a_diff.y < b_diff.x * b_diff.x + b_diff.y * b_diff.y)
                {
                    return true;
                }
                if (a_diff.x * a_diff.x + a_diff.y * a_diff.y > b_diff.x * b_diff.x + b_diff.y * b_diff.y)
                {
                    return false;
                }
                if (a_diff.z < b_diff.z)
                {
                    return true;
                }
                if (a_diff.z > b_diff.z)
                {
                    return false;
                }
                if (a_diff.x < b_diff.x)
                {
                    return true;
                }
                if (a_diff.x > b_diff.x)
                {
                    return false;
                }
                return a_diff.y < b_diff.y;
            }

            return a->distance_to(fort_entrance) < b->distance_to(fort_entrance);
        });

    room_category.clear();
    room_by_z.clear();
    for (auto r : rooms_and_corridors)
    {
        room_category[r->type].push_back(r);
        for (int32_t z = r->min.z; z <= r->max.z; z++)
        {
            room_by_z[z].insert(r);
        }
        for (auto f : r->layout)
        {
            room_by_z[r->min.z + f->pos.z].insert(r);
        }
    }
}

void Plan::build_dig_order()
{
    dig_order.clear();
    dig_next = 0;
    queued_construction.clear();
    queued_furniture.clear();
    blocked_construction_count = 0;
    if (!fort_entrance || rooms_and_corridors.empty())
    {
        return;
    }
    // Breadth-first from the entrance over the reverse of accesspath
    // (accesspath points child -> parent), so parents are dug
    // before the rooms that depend on them.
    std::map<room *, std::vector<room *>> children;
    for (room *r : rooms_and_corridors)
    {
        for (room *parent : r->accesspath)
        {
            children[parent].push_back(r);
        }
    }
    std::set<room *> visited;
    std::vector<room *> queue;
    queue.push_back(fort_entrance);
    visited.insert(fort_entrance);
    while (!queue.empty())
    {
        room *r = queue.front();
        queue.erase(queue.begin());
        dig_order.push_back(r);
        for (room *child : children[r])
        {
            if (child && visited.insert(child).second)
            {
                queue.push_back(child);
            }
        }
    }
}

// Check that tile is surrounded by solid rock/soil walls.
bool Plan::map_tile_in_rock(df::coord tile)
{
    for (int16_t dx = -1; dx <= 1; dx++)
    {
        for (int16_t dy = -1; dy <= 1; dy++)
        {
            df::tiletype *tt = Maps::getTileType(tile + df::coord(dx, dy, 0));
            if (!tt)
            {
                return false;
            }

            if (ENUM_ATTR(tiletype_shape, basic_shape, ENUM_ATTR(tiletype, shape, *tt)) != tiletype_shape_basic::Wall)
            {
                return false;
            }

            df::tiletype_material tm = ENUM_ATTR(tiletype, material, *tt);
            if (tm != tiletype_material::STONE && tm != tiletype_material::MINERAL && tm != tiletype_material::SOIL && tm != tiletype_material::ROOT)
            {
                return false;
            }
        }
    }
    return true;
}
