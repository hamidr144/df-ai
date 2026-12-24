#pragma once

#include "dfhack_shared.h"

class AI;

// citizen counting plus basic labour
// assignment. Every active adult citizen gets the production
// labours needed to dig, build, farm and cook (the jobs the 
// plan creates). Nobles, military, trade, pets, deaths and
// occupations remain excluded; no synthetic input is issued.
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

    // Rebuild `citizen` from world->units.active and enable the
    // basic production labours on each citizen. Safe with no map
    // loaded: the set is cleared and nothing else happens.
    void update(color_ostream & out);

    void new_citizen(color_ostream & out, int32_t id);
    void del_citizen(color_ostream & out, int32_t id);

    std::string status();
};
