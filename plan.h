#pragma once

#include "dfhack_shared.h"
#include "room.h"

#include <functional>
#include <list>

#include "df/coord.h"
#include "df/furnace_type.h"
#include "df/tile_dig_designation.h"
#include "df/tiletype.h"
#include "df/workshop_type.h"

namespace df
{
    struct building;
    struct item;
    struct plant;
}

class AI;

// select one valid blueprint layout, designate
// one reachable indoor room (plus its accesspath chain, so miners can
// physically reach it) and monitor it until it is dug. No furnishing,
// construction, smoothing, cisterns, veins, caverns, stockpiles, farms,
// priorities, persistence or other AI systems. A layout that yields no
// reachable, suitable room is rejected without any digging.
class Plan
{
    AI & ai;
    std::vector<room *> rooms_and_corridors;
    std::map<room_type::type, std::vector<room *>> room_category;
    std::map<int32_t, std::set<room *>> room_by_z;
    room *fort_entrance;
    room *selected_room;
    bool setup_done;
    bool single_room_done;
    bool layout_rejected;
    int32_t setup_attempts;
    int64_t last_update_tick;
    int64_t last_setup_attempt_tick;
    std::string blocked_reason;

public:
    Plan(AI & ai);
    ~Plan();

    // Tries to select a layout once. Always CR_OK when a map is loaded:
    // an unsuitable site is reported through blocked_reason()/status()
    // instead of failing `enable df-ai`, and no digging is done.
    command_result startup(color_ostream & out);
    command_result onupdate_register(color_ostream & out);
    command_result onupdate_unregister(color_ostream & out);

    // Throttled (120 ticks) by absolute year/tick; retries layout
    // selection at most kMaxSetupAttempts times, then stops and reports
    // the blocked reason. Once a room is designated, re-designates a
    // tile only if its designation was cancelled while it is still a wall.
    void update(color_ostream & out);

    // Synchronous single-room setup. Returns true only when a layout was
    // converted into rooms_and_corridors; digging is done separately by
    // select_and_dig() so a rejected layout never designates a tile.
    bool setup_blueprint(color_ostream & out);

    void categorize_all();
    std::string status();
    const std::string & get_blocked_reason() const { return blocked_reason; }
    bool is_setup_done() const { return setup_done; }
    bool is_single_room_done() const { return single_room_done; }
    room * selected() const { return selected_room; }

    static df::coord surface_tile_at(int16_t tx, int16_t ty, bool allow_trees = false);
    static df::coord find_tree_base(df::coord t, df::plant **ptree = nullptr);

    bool map_tile_in_rock(df::coord tile);

    friend class AI;
    friend struct room;

private:
    static constexpr int32_t kMaxSetupAttempts = 3;
    static constexpr int64_t kUpdateIntervalTicks = 120;
    static constexpr int64_t kSetupRetryIntervalTicks = 1200;

    static int64_t absolute_tick(int32_t year, int32_t yeartick);
    void collect_access_chain(room *r, std::vector<room *> & chain, std::set<room *> & seen) const;
    bool validate_room(color_ostream & out, room *r);
    bool has_undesignated_wall(room *r) const;
    bool select_and_dig(color_ostream & out);
};

struct farm_allowed_materials_t
{
    std::set<df::tiletype_material> set;
    farm_allowed_materials_t();
};
extern farm_allowed_materials_t farm_allowed_materials;

// vim: et:sw=4:ts=4
