#pragma once

#include "dfhack_shared.h"

class AI;

// citizen counting plus basic labour
// assignment. Every active adult citizen gets the production
// labours needed to dig, build, farm and cook (the jobs the 
// plan creates). Nobles, pets, deaths and occupations remain
// excluded; military squads are handled separately by
// population_military.cpp, gated on config.military, and trade
// marking / trader request is handled separately by
// trade_manager.cpp, gated on config.trade. No synthetic input
// is issued.
namespace df
{
    struct squad;
    struct unit;
}

class Population
{
    AI & ai;

    // plugin_onupdate passes seen while the military is enabled.
    // update_military() acts only every 100th pass, mirroring
    // Camera. Default-initialised because Population's constructor
    // lives in population.cpp.
    uint32_t military_counter = 0;

    // plugin_onupdate passes seen while trade is enabled.
    // update_trading() acts only every 100th pass, mirroring
    // update_military(). Default-initialised because Population's
    // constructor lives in population.cpp.
    uint32_t trading_counter = 0;

public:
    std::set<int32_t> citizen;

    Population(AI & ai);
    ~Population();

    command_result startup(color_ostream & out);
    command_result onupdate_register(color_ostream & out);
    command_result onupdate_unregister(color_ostream & out);

    // Rebuild `citizen` from world->units.active and enable the
    // basic production labours on each citizen. Safe with no map
    // loaded: the set is cleared and nothing else happens.
    void update(color_ostream & out);

    // Direct-state military pass (population_military.cpp): create
    // and fill the first fortress squad, assign a ready barracks
    // when one exists, then tag enemies. No-op unless
    // config.military, a map and world are loaded, and throttled
    // to every 100th call.
    void update_military(color_ostream & out);

    // Direct-state trade pass (trade_manager.cpp): throttled,
    // gated on config.trade, and AtDepot-only. It requests a
    // trader at a built depot, reports on the TRADE-position
    // broker, and marks willing items for trade. No screens,
    // no negotiation: goods exchange stays with the player.
    // No-op unless config.trade, a map and world are loaded,
    // and throttled to every 100th call.
    void update_trading(color_ostream & out);

    // Kill-list attack/cancel helpers. Attack adds the unit id to
    // a squad's kill list; cancel removes it. An attack for a unit
    // already on a squad's kill list, or a cancel for a unit not on
    // it, is a no-op returning false. No synthetic input.
    bool military_random_squad_attack_unit(color_ostream & out, df::unit *u, const std::string & reason);
    bool military_all_squads_attack_unit(color_ostream & out, df::unit *u, const std::string & reason);
    bool military_squad_attack_unit(color_ostream & out, df::squad *squad, df::unit *u, const std::string & reason);
    bool military_cancel_attack_order(color_ostream & out, df::unit *u, const std::string & reason);
    bool military_cancel_attack_order(color_ostream & out, df::squad *squad, df::unit *u, const std::string & reason);

    void new_citizen(color_ostream & out, int32_t id);
    void del_citizen(color_ostream & out, int32_t id);

    std::string status();
};
