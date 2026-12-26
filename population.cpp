#include "ai.h"
#include "population.h"

#include "modules/Units.h"

#include "df/global_objects.h"
#include "df/unit.h"
#include "df/unit_labor.h"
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
    return CR_OK;
}

command_result Population::onupdate_register(color_ostream &)
{
    return CR_OK;
}

command_result Population::onupdate_unregister(color_ostream &)
{
    return CR_OK;
}

namespace
{
// Labours the plan actually needs: digging, wood/stone
// gathering, building, farming and food processing. Names are the
// DFHack unit_labor enum values used by the legacy population code
// (MINE, CUTWOOD, DIAGNOSE, ...); the full set is enabled so a
// newly arrived dwarf can take any job the plan creates without a
// separate assignment pass.
// Indexed values of the unit_labor enum (see df/unit_labor.h);
// stored as int32_t so the inner enum type name is not assumed.
// FISH is deliberately excluded (and explicitly disabled below):
// fishing is a desire job (special=true, bypasses the posting
// system) and on a pond embark it monopolises every dwarf,
// starving the dig postings the plan depends on. Food and drink
// come from farm plots and brewing instead.
// MINE and CUTWOOD are deliberately NOT in kBasicLabours: they
// are exclusive equipment labours (mining, woodcutting and
// hunting are mutually exclusive -- a dwarf holding an axe for
// woodcutting will not pick up a pickaxe, and dig postings stay
// unclaimed; see Steam discussion 599641410463868581). update()
// grants MINE to the first kMinerCount citizens and CUTWOOD to
// the rest, never both. HUNT is never enabled.
const int32_t kBasicLabours[] = {
    int32_t(unit_labor::STONECUTTER),
    int32_t(unit_labor::CARPENTER),
    int32_t(unit_labor::MASON),
    int32_t(unit_labor::COOK),
    int32_t(unit_labor::BREWER),
    int32_t(unit_labor::BUILD_CONSTRUCTION),
    int32_t(unit_labor::WOOD_CRAFT),
    int32_t(unit_labor::STONE_CRAFT),
    // Furniture jobs (ConstructBed/Table/Door/Cabinet/Blocks, ...)
    // require FORGE_FURNITURE in DF 53; without it no dwarf can
    // claim workshop furniture jobs generated from manager orders.
    int32_t(unit_labor::FORGE_FURNITURE),
    int32_t(unit_labor::PLANT),
    int32_t(unit_labor::HERBALIST),
    int32_t(unit_labor::MECHANIC),
    int32_t(unit_labor::TRAPPER),
    int32_t(unit_labor::OPERATE_PUMP),
    int32_t(unit_labor::HAUL_STONE),
    int32_t(unit_labor::HAUL_WOOD),
    int32_t(unit_labor::HAUL_ITEM),
    int32_t(unit_labor::HAUL_FOOD),
};

// Labours to switch off explicitly. Embarking dwarves arrive
// with all labours on, so excluding FISH from the enable list
// alone left fishing enabled and its desire jobs pre-empting
// miners. HUNT is disabled for the same exclusivity reason as
// CUTWOOD (above); the rest of the fishing chain goes with FISH.
const int32_t kDisabledLabours[] = {
    int32_t(unit_labor::FISH),
    int32_t(unit_labor::CLEAN_FISH),
    int32_t(unit_labor::DISSECT_FISH),
    int32_t(unit_labor::HUNT),
};

// Citizens granted MINE (and denied CUTWOOD) by Population::update.
// world->units.active order is stable across ticks, so the first
// citizens in that order stay miners. Two miners is enough for the
// single-room dig sequence; more would starve woodcutting.
constexpr int32_t kMinerCount = 2;
} // namespace

void Population::update(color_ostream &)
{
    citizen.clear();
    if (!Core::getInstance().isMapLoaded() || !world)
    {
        return;
    }
    int32_t citizen_index = 0;
    for (auto u : world->units.active)
    {
        if (!u || !Units::isCitizen(u) || Units::isBaby(u))
        {
            continue;
        }
        citizen.insert(u->id);
        for (auto labor : kBasicLabours)
        {
            u->status.labors[labor] = true;
        }
        for (auto labor : kDisabledLabours)
        {
            u->status.labors[labor] = false;
        }
        // Exclusive equipment labours: miners dig, the rest cut
        // wood, never both on the same dwarf. Squad members are
        // exempt: re-granting MINE/CUTWOOD here would pull them
        // back onto dig/woodcutting postings, and counting them
        // would shift which non-squad citizens become miners.
        if (u->military.squad_id != -1)
        {
            u->status.labors[unit_labor::MINE] = false;
            u->status.labors[unit_labor::CUTWOOD] = false;
            u->status.labors[unit_labor::HUNT] = false;
        }
        else if (citizen_index < kMinerCount)
        {
            u->status.labors[unit_labor::MINE] = true;
            u->status.labors[unit_labor::CUTWOOD] = false;
            citizen_index++;
        }
        else
        {
            u->status.labors[unit_labor::MINE] = false;
            u->status.labors[unit_labor::CUTWOOD] = true;
            citizen_index++;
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
