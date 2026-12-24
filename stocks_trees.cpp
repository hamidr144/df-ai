#include "ai.h"
#include "stocks.h"

#include "modules/Designations.h"
#include "modules/Maps.h"

#include "df/global_objects.h"
#include "df/plant.h"
#include "df/tile_designation.h"
#include "df/world.h"

REQUIRE_GLOBAL(world);

namespace
{
constexpr int32_t kWoodTarget = 10;
constexpr int32_t kTreesPerUpdate = 3;

bool tree_revealed(df::plant *tree)
{
    if (!tree)
    {
        return false;
    }
    df::coord pos = tree->pos;
    if (!Maps::isValidTilePos(pos.x, pos.y, pos.z))
    {
        return false;
    }
    df::tile_designation *des = Maps::getTileDesignation(pos);
    return des && !des->bits.hidden;
}
} // namespace

void Stocks::designate_trees(color_ostream & out)
{
    if (!world || !Core::getInstance().isMapLoaded())
    {
        return;
    }
    auto it = count_free.find(stock_item::wood);
    int32_t free_wood = it == count_free.end() ? 0 : it->second;
    if (free_wood >= kWoodTarget)
    {
        return;
    }
    int32_t designated = 0;
    for (auto *tree : world->plants.tree_dry)
    {
        if (designated >= kTreesPerUpdate)
        {
            return;
        }
        if (tree_revealed(tree) && !Designations::isPlantMarked(tree) &&
            Designations::markPlant(tree))
        {
            designated++;
            ai.debug(out, "designated tree at (" + std::to_string(tree->pos.x) + ", " +
                              std::to_string(tree->pos.y) + ", " +
                              std::to_string(tree->pos.z) + ") for chopping");
        }
    }
    for (auto *tree : world->plants.tree_wet)
    {
        if (designated >= kTreesPerUpdate)
        {
            return;
        }
        if (tree_revealed(tree) && !Designations::isPlantMarked(tree) &&
            Designations::markPlant(tree))
        {
            designated++;
            ai.debug(out, "designated tree at (" + std::to_string(tree->pos.x) + ", " +
                              std::to_string(tree->pos.y) + ", " +
                              std::to_string(tree->pos.z) + ") for chopping");
        }
    }
}
