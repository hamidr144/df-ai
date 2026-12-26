#include "ai.h"
#include "stocks.h"

#include "modules/Maps.h"

#include <set>

#include "df/global_objects.h"
#include "df/item.h"
#include "df/item_foodst.h"
#include "df/plant_raw.h"
#include "df/world.h"

REQUIRE_GLOBAL(world);

namespace
{
struct CountSpec
{
    stock_item::item key;
    df::items_other_id oidx;
};

// Keys counted from world->items.other buckets. food_storage uses
// ANY_GOOD_FOOD (all food items) and drink uses DRINK. meal is
// counted separately below: only item_foodst (prepared meals),
// not raw food, which the ANY_GOOD_FOOD bucket also holds.
const CountSpec kCountSpecs[] = {
    { stock_item::bed, items_other_id::BED },
    { stock_item::chair, items_other_id::CHAIR },
    { stock_item::table, items_other_id::TABLE },
    { stock_item::door, items_other_id::DOOR },
    { stock_item::cabinet, items_other_id::CABINET },
    { stock_item::armor_stand, items_other_id::ARMORSTAND },
    { stock_item::chest, items_other_id::BOX },
    { stock_item::block, items_other_id::BLOCKS },
    { stock_item::stone, items_other_id::BOULDER },
    { stock_item::wood, items_other_id::WOOD },
    { stock_item::barrel, items_other_id::BARREL },
    { stock_item::bucket, items_other_id::BUCKET },
    { stock_item::mechanism, items_other_id::TRAPPARTS },
    { stock_item::food_storage, items_other_id::ANY_GOOD_FOOD },
    { stock_item::drink, items_other_id::DRINK },
};
} // namespace

void Stocks::update(color_ostream & out)
{
    count_free.clear();
    count_total.clear();
    if (!Core::getInstance().isMapLoaded() || !world)
    {
        return;
    }
    for (auto spec : kCountSpecs)
    {
        int32_t free_count = 0;
        int32_t total = 0;
        for (auto *i : world->items.other[spec.oidx])
        {
            total++;
            if (is_item_free(i))
            {
                free_count++;
            }
        }
        count_free[spec.key] = free_count;
        count_total[spec.key] = total;
    }
    // Meals: prepared food only (item_foodst). Raw food (plants,
    // meat, ...) stays in food_storage so cooking can consume it.
    {
        int32_t free_count = 0;
        int32_t total = 0;
        for (auto *i : world->items.other[items_other_id::ANY_GOOD_FOOD])
        {
            if (!virtual_cast<df::item_foodst>(i))
            {
                continue;
            }
            total++;
            if (is_item_free(i))
            {
                free_count++;
            }
        }
        count_free[stock_item::meal] = free_count;
        count_total[stock_item::meal] = total;
    }
    // Drink-capable crops: count PLANT / PLANT_GROWTH items whose
    // material is that of a DRINK-flagged plant_raw. queue_need in
    // the legacy stack keyed these off drink_plants/drink_fruits
    // sets that the slim Stocks never built, so drink brewing had
    // no input counts at all. Match the full (material type, index)
    // pair from plant_raw::material_defs: plant materials are not
    // type 0 (verified live on region46: plump helmet items are
    // material 419:173), and the index alone is not unique across
    // material types.
    {
        std::set<std::pair<int32_t, int32_t>> drink_mats;
        for (auto *p : world->raws.plants.all)
        {
            if (p && p->flags.is_set(plant_raw_flags::DRINK))
            {
                drink_mats.insert({ p->material_defs.type[plant_material_def::basic_mat],
                                    p->material_defs.idx[plant_material_def::basic_mat] });
            }
        }
        auto count_drink = [&](df::items_other_id oidx) -> int32_t
        {
            int32_t free_count = 0;
            for (auto *i : world->items.other[oidx])
            {
                if (i && drink_mats.count({ i->getMaterial(), i->getMaterialIndex() }) && is_item_free(i))
                {
                    free_count++;
                }
            }
            return free_count;
        };
        count_free[stock_item::drink_plant] = count_drink(items_other_id::PLANT);
        count_free[stock_item::drink_fruit] = count_drink(items_other_id::PLANT_GROWTH);
        count_total[stock_item::drink_plant] = int32_t(world->items.other[items_other_id::PLANT].size());
        count_total[stock_item::drink_fruit] = int32_t(world->items.other[items_other_id::PLANT_GROWTH].size());
    }
    queue_basic_needs(out);
    designate_trees(out);
}
