#include "ai.h"
#include "stocks.h"

#include "modules/Maps.h"
#include "modules/Materials.h"

#include "df/biome_type.h"
#include "df/building_farmplotst.h"
#include "df/global_objects.h"
#include "df/material.h"
#include "df/material_flags.h"
#include "df/plant_raw.h"
#include "df/tile_designation.h"
#include "df/world.h"

REQUIRE_GLOBAL(world);

void Stocks::farmplot(color_ostream & out, room *r)
{
    if (!r || !world)
    {
        return;
    }
    df::building_farmplotst *bld = virtual_cast<df::building_farmplotst>(r->dfbuilding());
    if (!bld || bld->getBuildStage() != bld->getMaxBuildStage())
    {
        return; // not built yet: Plan::update calls again when complete
    }
    df::coord pos = r->pos();
    if (!Maps::isValidTilePos(pos.x, pos.y, pos.z))
    {
        return;
    }
    bool subterranean = false;
    if (auto *des = Maps::getTileDesignation(pos))
    {
        subterranean = des->bits.subterranean;
    }
    df::biome_type biome = biome_type::SUBTERRANEAN_WATER;
    if (!subterranean)
    {
        df::coord2d region(Maps::getTileBiomeRgn(pos));
        biome = Maps::getBiomeType(region.x, region.y);
    }
    df::plant_raw_flags plant_biome;
    if (!find_enum_item(&plant_biome, "BIOME_" + enum_item_key(biome)))
    {
        ai.debug(out, "stocks: could not find plant raw flag for biome " + enum_item_key(biome));
        return;
    }

    // First non-tree, seed-bearing plant of this biome, in any
    // season. Prefer a drink-bearing plant: with no Still the farm
    // only ever filled food stocks and drink declined from embark
    // stock (region45: 12 -> 8 over a season). Fall back to an
    // edible (raw or cooked) plant when the biome has no drink
    // crop. Deliberately simpler than the legacy four-season
    // rotation: one crop for all seasons is enough to produce.
    for (bool drink_only : { true, false })
    {
        for (int32_t i = 0; i < int32_t(world->raws.plants.all.size()); i++)
        {
            df::plant_raw *p = world->raws.plants.all[i];
            if (!p->flags.is_set(plant_biome))
            {
                continue;
            }
            if (p->flags.is_set(plant_raw_flags::TREE) || !p->flags.is_set(plant_raw_flags::SEED))
            {
                continue;
            }
            MaterialInfo pm(p->material_defs.type[plant_material_def::basic_mat],
                            p->material_defs.idx[plant_material_def::basic_mat]);
            if (!pm.material)
            {
                continue;
            }
            bool edible = pm.material->flags.is_set(material_flags::EDIBLE_RAW) ||
                          pm.material->flags.is_set(material_flags::EDIBLE_COOKED);
            if (drink_only)
            {
                if (!p->flags.is_set(plant_raw_flags::DRINK))
                {
                    continue;
                }
            }
            else if (!edible && !p->flags.is_set(plant_raw_flags::DRINK))
            {
                continue;
            }
            for (int8_t season = 0; season < 4; season++)
            {
                if (p->flags.is_set(df::plant_raw_flags(season)))
                {
                    bld->plant_id[season] = i;
                }
            }
            bld->farm_flags.bits.seasonal_fertilize = true;
            ai.debug(out, "planted farmplot " + AI::describe_room(r) + " with " + p->name);
            return;
        }
    }
    ai.debug(out, "stocks: no legal plants for farmplot " + AI::describe_room(r));
}
