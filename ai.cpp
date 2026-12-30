#include "ai.h"
#include "debug.h"
#include "plan.h"
#include "plan_setup.h"

#include <sstream>

#include "modules/Maps.h"

#include "df/global_objects.h"
#include "df/map_block.h"
#include "df/tile_designation.h"
#include "df/viewscreen_dwarfmodest.h"
#include "df/world.h"

REQUIRE_GLOBAL(cur_year);
REQUIRE_GLOBAL(cur_year_tick);
REQUIRE_GLOBAL(world);

AI::AI() :
    rng{ 0 },
    pop{ *this },
    plan{ *this },
    stocks{ *this },
    camera{ *this }
{
}

AI::~AI()
{
}

std::string AI::timestamp(int32_t y, int32_t t)
{
    return std::to_string(y) + "/" + std::to_string(t / 1200) + "/" + std::to_string((t % 1200) / 50);
}

std::string AI::timestamp()
{
    if (!cur_year || !cur_year_tick)
    {
        return "(no time)";
    }
    return timestamp(*cur_year, *cur_year_tick);
}

std::string AI::describe_name(const df::language_name & name, bool, bool)
{
    // DF 53 language_name has no singular/singular_english fields.
    if (!name.first_name.empty())
    {
        return name.first_name;
    }
    if (!name.nickname.empty())
    {
        return name.nickname;
    }
    return "(unnamed)";
}

std::string html_escape(const std::string & str)
{
    std::string out;
    for (char c : str)
    {
        switch (c)
        {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += "&quot;"; break;
        case '\'': out += "&#39;"; break;
        default: out += c; break;
        }
    }
    return out;
}

static void write_log_message(std::ofstream & log, const std::string & str)
{
    size_t pos = 0;
    for (;;)
    {
        size_t end = str.find('\n', pos);
        if (end == std::string::npos)
        {
            log << str.substr(pos) << '\n';
            break;
        }
        log << str.substr(pos, end - pos) << "\n                 ";
        pos = end + 1;
    }
    log.flush();
}

void AI::debug(color_ostream & out, const std::string & str)
{
    if (config.write_console)
    {
        out << "df-ai: " << str << std::endl;
    }

    if (!config.write_log)
    {
        return;
    }

    if (logger.fail())
    {
        logger.close();
        logger.clear();
    }

    if (!logger.is_open())
    {
        logger.open("df-ai.log", std::ios::out | std::ios::app);
        if (!logger.is_open() || logger.fail())
        {
            logger.close();
            logger.clear();
            if (config.write_console)
            {
                out << "df-ai: failed to open df-ai.log." << std::endl;
            }
            return;
        }
    }

    write_log_message(logger, timestamp() + " " + str);
    if (logger.fail())
    {
        logger.close();
        logger.clear();
        if (config.write_console)
        {
            out << "df-ai: failed to write df-ai.log." << std::endl;
        }
    }
}

command_result AI::startup(color_ostream & out)
{
    if (!Core::getInstance().isMapLoaded())
    {
        out << "df-ai: refusing to start: no map is loaded." << std::endl;
        return CR_FAILURE;
    }
    // Resume a saved plan when one exists for this save. A present
    // but incompatible file is rejected: re-placing a fresh layout
    // over an established fort would duplicate rooms and jobs.
    bool file_present = false;
    if (plan.resume(out, file_present))
    {
        return CR_OK;
    }
    if (file_present)
    {
        out << "df-ai: refusing to start: saved plan is missing fields, "
               "has an incompatible format version, or belongs to a "
               "different save." << std::endl;
        return CR_FAILURE;
    }
    // Plan::startup() always returns CR_OK with a map loaded; an
    // unsuitable site is reported through Plan::status(), not here.
    return plan.startup(out);
}

command_result AI::persist(color_ostream & out)
{
    return plan.persist(out);
}

void AI::update(color_ostream & out)
{
    if (!Core::getInstance().isMapLoaded())
    {
        return;
    }
    pop.update(out);
    stocks.update(out);
    plan.update(out);
    pop.update_military(out);
    pop.update_trading(out);
    camera.update(out);
}

std::string AI::describe_room(room *r, bool)
{
    if (!r)
    {
        return "(unknown room)";
    }
    std::ostringstream s;
    s << r->type;
    if (r->type == room_type::corridor)
    {
        s << " (" << r->corridor_type << ")";
    }
    if (!r->comment.empty())
    {
        s << " \"" << r->comment << "\"";
    }
    s << " at (" << r->min.x << ", " << r->min.y << ", " << r->min.z << ")-("
      << r->max.x << ", " << r->max.y << ", " << r->max.z << ")";
    return s.str();
}

std::string AI::describe_furniture(furniture *f, bool)
{
    if (!f)
    {
        return "(unknown furniture)";
    }
    std::ostringstream s;
    s << f->type << " at (" << f->pos.x << ", " << f->pos.y << ", " << f->pos.z << ")";
    if (!f->comment.empty())
    {
        s << " \"" << f->comment << "\"";
    }
    return s.str();
}

void AI::dig_tile(df::coord t, df::tile_dig_designation dig)
{
    if (!Maps::isValidTilePos(t.x, t.y, t.z))
    {
        return;
    }
    df::tiletype *tt = Maps::getTileType(t);
    if (!tt)
    {
        return;
    }
    if (ENUM_ATTR(tiletype, material, *tt) == tiletype_material::TREE && dig != tile_dig_designation::No)
    {
        dig = tile_dig_designation::Default;
        t = Plan::find_tree_base(t);
        if (!t.isValid())
        {
            return;
        }
        tt = Maps::getTileType(t);
        if (!tt)
        {
            return;
        }
    }

    df::tile_designation *des = Maps::getTileDesignation(t);
    if (!des)
    {
        return;
    }
    if (dig != tile_dig_designation::No && world)
    {
        // A job already exists for this tile: leave the designation
        // and block cooldown alone. Re-writing the designation and
        // resetting dsgn_check_cooldown makes DF cancel the live job
        // and create a fresh one, so an assigned FellTree job never
        // survives long enough to fell its tree (region43: the same
        // two trunk postings churned through 79 job ids in ~10k
        // ticks). This check must not be gated on des->bits.dig == No:
        // DF keeps a FellTree designation in place while its job is
        // pending, unlike Dig jobs.
        for (auto job : world->jobs.list)
        {
            if ((ENUM_ATTR(job_type, type, job->job_type) == job_type_class::Digging || ENUM_ATTR(job_type, type, job->job_type) == job_type_class::Gathering) && job->pos == t)
            {
                // Someone already en route to dig here; avoid
                // 'Inappropriate dig square' spam.
                return;
            }
        }
    }

    des->bits.dig = dig;
    if (auto occupancy = Maps::getTileOccupancy(t))
    {
        occupancy->bits.dig_marked = 0;
    }
    if (dig != tile_dig_designation::No)
    {
        auto block = Maps::getTileBlock(t);
        if (block)
        {
            block->flags.bits.designated = true;
            block->dsgn_check_cooldown = 0;
        }
    }
}

df::coord AI::fort_entrance_pos()
{
    room *r = plan.fort_entrance;
    if (!r)
    {
        df::coord invalid;
        invalid.clear();
        return invalid;
    }
    return df::coord((r->min.x + r->max.x) / 2, (r->min.y + r->max.y) / 2, r->max.z);
}

room *AI::find_room(room_type::type type)
{
    if (plan.room_category.empty())
    {
        for (auto r : plan.rooms_and_corridors)
        {
            if (r->type == type)
            {
                return r;
            }
        }
        return nullptr;
    }

    auto cat = plan.room_category.find(type);
    if (cat != plan.room_category.end() && !cat->second.empty())
    {
        return cat->second.front();
    }

    return nullptr;
}

room *AI::find_room(room_type::type type, std::function<bool(room *)> b)
{
    if (plan.room_category.empty())
    {
        for (auto r : plan.rooms_and_corridors)
        {
            if (r->type == type && b(r))
            {
                return r;
            }
        }
        return nullptr;
    }

    auto cat = plan.room_category.find(type);
    if (cat != plan.room_category.end())
    {
        for (auto r : cat->second)
        {
            if (b(r))
            {
                return r;
            }
        }
    }

    return nullptr;
}

room *AI::find_room_at(df::coord t)
{
    if (plan.room_by_z.empty())
    {
        for (auto r : plan.rooms_and_corridors)
        {
            if (r->safe_include(t))
            {
                return r;
            }
        }
        return nullptr;
    }

    auto by_z = plan.room_by_z.find(t.z);
    if (by_z == plan.room_by_z.end())
    {
        return nullptr;
    }
    for (auto r : by_z->second)
    {
        if (r->safe_include(t))
        {
            return r;
        }
    }
    return nullptr;
}

// Same as the legacy spiral_search, starting with the centre of each side.
df::coord AI::spiral_search(df::coord t, int16_t max, int16_t min, int16_t step, std::function<bool(df::coord)> b)
{
    if (min == 0)
    {
        if (b(t))
            return t;
        min += step;
    }
    const static struct sides
    {
        std::vector<df::coord> vec;
        sides()
        {
            vec.push_back(df::coord(0, 1, 0));
            vec.push_back(df::coord(1, 0, 0));
            vec.push_back(df::coord(0, -1, 0));
            vec.push_back(df::coord(-1, 0, 0));
        }
    } sides;
    for (int16_t r = min; r <= max; r += step)
    {
        for (auto it = sides.vec.begin(); it != sides.vec.end(); it++)
        {
            df::coord tt = t + *it * r;
            if (Maps::isValidTilePos(tt.x, tt.y, tt.z) && b(tt))
                return tt;
        }

        for (size_t s = 0; s < sides.vec.size(); s++)
        {
            df::coord dr = sides.vec[(s + sides.vec.size() - 1) % sides.vec.size()];
            df::coord dv = sides.vec[s];

            for (int16_t v = -r; v < r; v += step)
            {
                if (v == 0)
                    continue;

                df::coord tt = t + dr * r + dv * v;
                if (Maps::isValidTilePos(tt.x, tt.y, tt.z) && b(tt))
                    return tt;
            }
        }
    }

    df::coord invalid;
    invalid.clear();
    return invalid;
}

std::string AI::status()
{
    std::ostringstream str;
    str << dfai_status_summary(*this) << ", " << plan.status()
        << ", " << stocks.status() << ", " << camera.status();
    return str.str();
}

BOOST_NOINLINE std::ostream & dfai_debug_log()
{
    static std::ofstream log;

    if (BOOST_UNLIKELY(!log.is_open()))
    {
        log.open("df-ai-debug.log", std::ios::out | std::ios::app);
        log << "\n\ndf-ai debug log opened. version information follows:" << std::endl;
        ai_version(log);

        color_ostream_proxy out(Core::getInstance().getConsole());
        out << std::endl;
        out << std::endl;
        out << COLOR_LIGHTRED << "It was inevitable. ";
        out << COLOR_YELLOW << "df-ai has encountered an issue." << std::endl;
        out << "Some information that might help fix this has been written to a file named ";
        out << COLOR_LIGHTCYAN << "df-ai-debug.log";
        out << COLOR_YELLOW << " in your Dwarf Fortress folder." << std::endl;
        out << "If you would like to help, create an issue at https://github.com/BenLubar/df-ai/issues/new (you can drag or copy and paste the log file into the editor)." << std::endl;

#ifndef DFAI_RELEASE
        out << COLOR_LIGHTRED << "If your game crashes after this message, please attach a debugger or use a release mode version of df-ai." << std::endl;
#endif
        out << std::endl;
        out << std::endl;
    }

    return log;
}

// Citizen/tick status helper. Read-only:
// map/world readiness comes from Core, the citizen count from the
// Population set, and tick progress from the DF year/tick globals.
// Issues no orders, synthetic input, external traffic or persistence.
std::string dfai_status_summary(const AI & ai)
{
    constexpr int32_t yearlen = 12 * 28 * 1200;
    const int32_t year = cur_year ? *cur_year : -1;
    const int32_t tick = cur_year_tick ? *cur_year_tick : -1;
    const int32_t tick_percent = (tick >= 0 && yearlen > 0) ? (tick * 100 / yearlen) : -1;

    std::ostringstream str;
    str << "map: " << (Core::getInstance().isMapLoaded() ? "loaded" : "not loaded");
    str << ", world: " << (Core::getInstance().isWorldLoaded() ? "loaded" : "not loaded");
    str << ", citizens: " << ai.pop.citizen.size();
    if (year >= 0 && tick >= 0)
    {
        str << ", year " << year << ", tick " << tick << " (" << tick_percent << "% of year)";
    }
    else
    {
        str << ", year/tick: unavailable";
    }
    return str.str();
}
