#pragma once

#include "dfhack_shared.h"

class AI;

// citizen counting only. Labour, nobles, military, trade, pets,
// deaths and occupations are excluded; `ai` status uses `citizen` for
// the citizen/tick summary. No orders or synthetic input are issued.
class Population
{
    AI & ai;

public:
    std::set<int32_t> citizen;

    Population(AI & ai);
    ~Population();

    command_result startup(color_ostream & out);
    command_result onupdate_register(color_ostream & out);
    command_result onupdate_unregister(color_ostream & out);

    // Rebuild `citizen` from world->units.active. Safe with no map loaded:
    // the set is cleared and nothing else happens.
    void update(color_ostream & out);

    void new_citizen(color_ostream & out, int32_t id);
    void del_citizen(color_ostream & out, int32_t id);

    std::string status();
};
