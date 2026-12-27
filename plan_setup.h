#pragma once

#include "ai.h"
#include "blueprint.h"

#include <functional>
#include <map>
#include <string>
#include <vector>

// synchronous, map-API-only layout selection.
// The legacy ExclusiveCallback/dfplex viewscreen setup (and its Boost
// coroutine dependency) is gone; Run() reports progress on the console
// and returns instead of yielding. Only the start blueprint, as a
// fallback one connected blueprint, a best-effort merged
// corridor/farm attempt (corridors capped at 4, to expose exits
// some farm blueprints need), a best-effort bedroom attempt
// (cluster plus sub-bedrooms, corridors capped at 4) and a
// best-effort workshop attempt (Carpenters, then a Still for drink
// supply, corridors capped at 4) and a best-effort trade depot
// attempt (one generic01_depot on open surface near the entrance)
// are placed; the full fortress build, outdoor zones, caverns,
// veins, aqueducts and priorities are excluded. A failed
// corridor/farm, bedroom, workshop or depot attempt does not
// reject an otherwise valid layout. Run() returns
// false without touching the map when no valid layout can be
// selected.
class PlanSetup
{
    AI & ai;
    int32_t next_noblesuite;
    int32_t quieter_count;

    std::vector<room_base::furniture_t *> layout;
    std::vector<room_base::room_t *> rooms;
    std::string blocked_reason;
    std::string selected_plan;

    std::map<df::coord, std::pair<room_base::roomindex_t, std::map<std::string, variable_string::context_t>>> room_connect;
    std::map<df::coord, std::string> corridor;
    std::map<df::coord, std::string> interior;
    std::map<df::coord, std::string> no_room;
    std::map<df::coord, std::string> no_corridor;

public:
    std::vector<std::pair<std::string, bool>> log;

    PlanSetup(AI &);
    ~PlanSetup();

    // Selects a layout and converts it into real rooms. Returns true
    // only on success; blocked_reason() explains a rejection.
    bool Run(color_ostream & out);
    const std::string & get_blocked_reason() const { return blocked_reason; }
    const std::string & get_selected_plan() const { return selected_plan; }

private:
    friend class Plan;

    void Log(color_ostream & out, const std::string &);
    void LogQuiet(const std::string &, bool);

    bool build_from_blueprint(const blueprints_t & blueprints);
    void create_from_blueprint(room * & fort_entrance, std::vector<room *> & real_rooms_and_corridors) const;

    bool add(const room_blueprint & rb, std::string & error, df::coord exit_location = df::coord());
    bool add(const room_blueprint & rb, room_base::roomindex_t parent, std::string & error, df::coord exit_location = df::coord());
    void add_count(const room_blueprint & rb, const blueprint_plan_template & plan, std::map<std::string, size_t> & counts, std::map<std::string, std::map<std::string, size_t>> & instance_counts);
    // Place the start blueprint only; build_single() below decides
    // whether a connected blueprint is also needed.
    bool build_single(const blueprints_t & blueprints, const blueprint_plan_template & plan);
    void clear();
    void find_available_blueprints(std::vector<const room_blueprint *> & available_blueprints, const std::map<std::string, size_t> & counts, const std::map<std::string, std::map<std::string, size_t>> & instance_counts, const blueprints_t & blueprints, const blueprint_plan_template & plan, const std::set<std::string> & available_tags_base, const std::function<bool(const room_blueprint &)> & check);
    void find_available_blueprints_start(std::vector<const room_blueprint *> & available_blueprints, const std::map<std::string, size_t> & counts, const std::map<std::string, std::map<std::string, size_t>> & instance_counts, const blueprints_t & blueprints, const blueprint_plan_template & plan);
    void find_available_blueprints_connect(std::vector<const room_blueprint *> & available_blueprints, const std::map<std::string, size_t> & counts, const std::map<std::string, std::map<std::string, size_t>> & instance_counts, const blueprints_t & blueprints, const blueprint_plan_template & plan);
    void find_available_blueprints_farm(std::vector<const room_blueprint *> & available_blueprints, const std::map<std::string, size_t> & counts, const std::map<std::string, std::map<std::string, size_t>> & instance_counts, const blueprints_t & blueprints, const blueprint_plan_template & plan);
    // Outdoor farm blueprints (generic01_outdoor_farm) from the plan's
    // outdoor tag set; placed on random surface points, not via exits.
    void find_available_blueprints_outdoor_farm(std::vector<const room_blueprint *> & available_blueprints, const std::map<std::string, size_t> & counts, const std::map<std::string, std::map<std::string, size_t>> & instance_counts, const blueprints_t & blueprints, const blueprint_plan_template & plan);
    void find_available_blueprints_corridor(std::vector<const room_blueprint *> & available_blueprints, const std::map<std::string, size_t> & counts, const std::map<std::string, std::map<std::string, size_t>> & instance_counts, const blueprints_t & blueprints, const blueprint_plan_template & plan);
    // Bedroom cluster blueprints (generic01_bedrooms / generic01_dormitory)
    // reachable from a pending exit; their own exits then expose the
    // individual bedroom sub-blueprints.
    void find_available_blueprints_bedrooms(std::vector<const room_blueprint *> & available_blueprints, const std::map<std::string, size_t> & counts, const std::map<std::string, std::map<std::string, size_t>> & instance_counts, const blueprints_t & blueprints, const blueprint_plan_template & plan);
    // Individual bedroom sub-blueprints (room_type::bedroom) reachable
    // from a pending exit, e.g. a cluster corridor's exits.
    void find_available_blueprints_bedroom(std::vector<const room_blueprint *> & available_blueprints, const std::map<std::string, size_t> & counts, const std::map<std::string, std::map<std::string, size_t>> & instance_counts, const blueprints_t & blueprints, const blueprint_plan_template & plan);
    // Workshop blueprints of one workshop_type (e.g. Still, Carpenters)
    // reachable from a pending exit.
    void find_available_blueprints_workshop(std::vector<const room_blueprint *> & available_blueprints, const std::map<std::string, size_t> & counts, const std::map<std::string, std::map<std::string, size_t>> & instance_counts, const blueprints_t & blueprints, const blueprint_plan_template & plan, df::workshop_type wtype);
    // Trade depot blueprints (generic01_depot) from the plan's
    // outdoor tag set; placed on open surface near the entrance,
    // not via exits.
    void find_available_blueprints_depot(std::vector<const room_blueprint *> & available_blueprints, const std::map<std::string, size_t> & counts, const std::map<std::string, std::map<std::string, size_t>> & instance_counts, const blueprints_t & blueprints, const blueprint_plan_template & plan);
    // True when every tile of the depot blueprint at pos is open
    // surface: no tree, wall, flowing or standing water.
    bool depot_tiles_clear(const room_blueprint & rb, df::coord pos) const;
    bool can_add_room(const room_blueprint & rb, df::coord pos);
    bool try_add_room_start(const room_blueprint & rb, std::map<std::string, size_t> & counts, std::map<std::string, std::map<std::string, size_t>> & instance_counts, const blueprint_plan_template & plan);
    bool try_add_room_outdoor_shared(const room_blueprint & rb, std::map<std::string, size_t> & counts, std::map<std::string, std::map<std::string, size_t>> & instance_counts, const blueprint_plan_template & plan, int16_t x, int16_t y);
    bool try_add_room_connect(const room_blueprint & rb, std::map<std::string, size_t> & counts, std::map<std::string, std::map<std::string, size_t>> & instance_counts, const blueprint_plan_template & plan);
    void handle_stairs_special();
};
