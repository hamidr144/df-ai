#pragma once

#include "dfhack_shared.h"
#include "config.h"
#include "room.h"

#include <ctime>
#include <fstream>
#include <functional>
#include <random>

#include "df/coord.h"
#include "df/interface_key.h"
#include "df/language_name.h"

#include "json/json.h"

namespace df
{
    struct activity_event_conflictst;
    struct job;
    struct squad;
    struct unit;
}

#include "population.h"
#include "plan.h"
#include "stocks.h"
#include "camera.h"

std::string html_escape(const std::string & str);
inline std::string maybe_escape(const std::string & str, bool html)
{
    return html ? html_escape(str) : str;
}
void ai_version(std::ostream & out, bool html = false);

// Read-only status helper: citizen count from
// Population and year/tick from the DF globals. Issues no orders, input,
// external traffic or persistence.
std::string dfai_status_summary(const AI & ai);

class AI
{
public:
    std::mt19937 rng;
    std::ofstream logger;
    Population pop;
    Plan plan;
    Stocks stocks;
    Camera camera;

    AI();
    ~AI();

    static std::string timestamp(int32_t y, int32_t t);
    static std::string timestamp();

    static std::string describe_name(const df::language_name & name, bool in_english = false, bool only_last_part = false);
    static std::string describe_unit(df::unit *u, bool html = false);

    // Military tagging (military.cpp): read-only state queries plus
    // kill-list order edits via Population. tag_enemies returns
    // false immediately unless config.military is set and a map and
    // world are loaded.
    bool tag_enemies(color_ostream & out);
    df::unit *is_attacking_citizen(df::unit *u);
    df::unit *is_hunting_target(df::unit *u);
    bool is_in_conflict(df::unit *u, std::function<bool(df::activity_event_conflictst *)> filter);

    void debug(color_ostream & out, const std::string & str);

    command_result startup(color_ostream & out);
    // Saves the plan to the current save folder; called on disable,
    // shutdown and map unload before the AI object is dropped.
    command_result persist(color_ostream & out);
    // One plugin_onupdate pass: refresh the citizen list, drive the
    // single-room plan, update military squads when enabled, and
    // centre the camera on the follow target. No synthetic input.
    void update(color_ostream & out);

    // Clears pending announcements and unpauses via direct state
    // only (World::SetPauseState). Returns false when no map/world
    // is loaded, or when the game is still paused afterwards (e.g.
    // a UI screen holds the pause, which state APIs alone cannot
    // clear). Safe with no map/world loaded.
    bool unpause();

    static std::string describe_room(room *r, bool html = false);
    static std::string describe_furniture(furniture *f, bool html = false);

    static void dig_tile(df::coord t, df::tile_dig_designation dig = tile_dig_designation::Default);

    df::coord fort_entrance_pos();
    room *find_room(room_type::type type);
    room *find_room(room_type::type type, std::function<bool(room *)> b);
    room *find_room_at(df::coord t);
    inline bool map_tile_intersects_room(df::coord t)
    {
        for (int dx = -1; dx <= 1; dx++)
        {
            for (int dy = -1; dy <= 1; dy++)
            {
                if (find_room_at(t + df::coord(dx, dy, 0)) != nullptr)
                {
                    return true;
                }
            }
        }

        return false;
    }

    static df::coord spiral_search(df::coord t, int16_t max, int16_t min, int16_t step, std::function<bool(df::coord)> b);
    static inline df::coord spiral_search(df::coord t, int16_t max, int16_t min, std::function<bool(df::coord)> b)
    {
        return spiral_search(t, max, min, 1, b);
    }
    static inline df::coord spiral_search(df::coord t, int16_t max, std::function<bool(df::coord)> b)
    {
        return spiral_search(t, max, 0, 1, b);
    }
    static inline df::coord spiral_search(df::coord t, std::function<bool(df::coord)> b)
    {
        return spiral_search(t, 100, 0, 1, b);
    }

    std::string status();
};
