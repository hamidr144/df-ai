#include "ai.h"
#include "population.h"

#include "modules/Units.h"

#include "df/global_objects.h"
#include "df/unit.h"
#include "df/world.h"

REQUIRE_GLOBAL(world);

Population::Population(AI & ai) :
    ai(ai),
    citizen()
{
}

Population::~Population()
{
}

command_result Population::startup(color_ostream &)
{
    // No labours, nobles, military or other population systems.
    return CR_OK;
}

command_result Population::onupdate_register(color_ostream &)
{
    // AI::update() drives Population::update() directly; no event
    // callbacks (dfplex) are used in this build.
    return CR_OK;
}

command_result Population::onupdate_unregister(color_ostream &)
{
    return CR_OK;
}

void Population::update(color_ostream &)
{
    citizen.clear();
    if (!Core::getInstance().isMapLoaded() || !world)
    {
        return;
    }
    for (auto u : world->units.active)
    {
        if (u && Units::isCitizen(u) && !Units::isBaby(u))
        {
            citizen.insert(u->id);
        }
    }
}

void Population::new_citizen(color_ostream &, int32_t id)
{
    citizen.insert(id);
}

void Population::del_citizen(color_ostream &, int32_t id)
{
    citizen.erase(id);
}

std::string Population::status()
{
    std::ostringstream str;
    str << "citizens: " << citizen.size();
    return str.str();
}
