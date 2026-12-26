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

// layout selection, chain-wide digging and, once the first
// room is dug, construction of the remaining dug rooms (stockpiles,
// workshops, furnaces, farmplots and layout furniture) plus
// assignment of citizens to the resulting beds/jobs. Digging and
// construction are synchronous and map-API-only: Buildings::*,
// world->manager_orders and unit labours. No ExclusiveCallback /
// viewscreen replay, smoothing, cisterns, trade or military.
// Persistence (plan_persist.cpp) saves the plan into the current
// save folder on disable/unload and resumes it on enable only
// when the saved format version and save_dir match this world.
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
    // BFS order from the entrance (parents before children), built
    // once when the layout is selected. Rooms are dug one at a time
    // in this order; construction starts only after single_room_done.
    std::vector<room *> dig_order;
    size_t dig_next;
    // Rooms whose primary building (stockpile/workshop/furnace/
    // farmplot) has been queued but not yet verified complete
    // (build stage == max build stage).
    std::set<room *> queued_construction;
    // Furniture slots queued (bld_id set) but not yet complete.
    std::set<furniture *> queued_furniture;
    int32_t blocked_construction_count;

public:
    Plan(AI & ai);
    ~Plan();

    command_result startup(color_ostream & out);
    command_result onupdate_register(color_ostream & out);
    command_result onupdate_unregister(color_ostream & out);

    // Throttled (120 ticks) by absolute year/tick. Digging proceeds
    // one room at a time in dig_order; after the first room is dug,
    // construction of dug rooms and assignment run on each update.
    void update(color_ostream & out);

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

    // Construction (plan_construct.cpp): synchronous Buildings::*
    // calls only. Returns true when the primary building was queued
    // (or already complete); sets `reason` when blocked.
    bool construct_room(color_ostream & out, room *r, std::ostream & reason);
    // Attempts every layout furniture slot of a dug room that is not
    // yet built; returns the number of slots queued this call.
    int32_t furnish_room(color_ostream & out, room *r);
    // True when a room's primary building exists and is fully built.
    bool construction_complete(room *r) const;
    // True when every layout furniture slot of r is built and complete.
    bool furniture_complete(room *r) const;

    // Assignment (plan_assign.cpp): reserves completed beds for
    // citizens and records workshop/farmplot users on dug, built
    // rooms. Slot reservation uses room::users / furniture::users.
    void assign(color_ostream & out);

    friend class AI;
    friend struct room;

private:
    static constexpr int32_t kMaxSetupAttempts = 3;
    static constexpr int64_t kUpdateIntervalTicks = 120;
    static constexpr int64_t kSetupRetryIntervalTicks = 1200;

    static int64_t absolute_tick(int32_t year, int32_t yeartick);
    void collect_access_chain(room *r, std::vector<room *> & chain, std::set<room *> & seen) const;
    // Promote every chain room still marked `dig` to `dug`. Callers
    // have already verified is_dug() for the whole chain; only
    // selected_room used to be promoted, leaving chain-only rooms
    // (bedrooms, corridors) stuck at `dig` so they were never
    // furnished or counted.
    void mark_chain_dug(const std::vector<room *> & chain) const;
    bool validate_room(color_ostream & out, room *r);
    bool has_undesignated_wall(room *r) const;
    bool select_and_dig(color_ostream & out);
    void build_dig_order();
    // Designates the next undug room in dig_order (chain-wide).
    // Returns true when a room is currently being dug.
    bool dig_next_room(color_ostream & out);
    // Forces one unclaimed digging posting for the selected room's
    // access chain onto the nearest idle citizen with the MINE
    // labour. Population grants MINE only to dwarves without
    // CUTWOOD (exclusive equipment labours), so they can fetch a
    // pickaxe for the job; vanilla posting application left dig
    // postings unclaimed for minutes while everyone held both
    // labours and an axe.
    void assign_dig_jobs(color_ostream & out);
    // Verifies queued construction/furniture against build stages,
    // then queues construction for dug rooms. Called only after
    // single_room_done.
    void progress_construction(color_ostream & out);
    // Appoints a non-miner citizen as MANAGER and creates an Office
    // civzone on the first dug non-primary room. Manager orders
    // stay unvalidated without a manager + office, so no workshop
    // jobs are generated. Idempotent.
    void ensure_manager(color_ostream & out);
    bool office_exists_for(df::unit *manager) const;
    bool appoint_manager(color_ostream & out, df::unit *unit);
    bool create_office(color_ostream & out, df::unit *manager);

public:
    // Persistence (plan_persist.cpp). persist() serializes the plan
    // fully in memory, then writes it to
    // data/save/<save folder>/df-ai-plan.dat; resume() loads it back
    // when the file exists, sets file_present, and returns true only
    // when the format version and save_dir match this world. load()
    // parses into locals and commits only on full success, so a
    // present-but-invalid file is rejected without touching state.
    command_result persist(color_ostream & out);
    // Static: the `ai reset` recovery command must work while the
    // plugin is disabled, when no Plan/AI instance exists.
    static command_result unpersist(color_ostream & out);
    bool resume(color_ostream & out, bool & file_present);
    bool load(std::istream & in);

private:
    static std::string persist_path();
    void save(std::ostream & out);
};

struct farm_allowed_materials_t
{
    std::set<df::tiletype_material> set;
    farm_allowed_materials_t();
};
extern farm_allowed_materials_t farm_allowed_materials;

// vim: et:sw=4:ts=4
