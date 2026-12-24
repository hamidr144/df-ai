#pragma once

#include "dfhack_shared.h"
#include "json/json.h"

#define STOCKS_ENUMS \
BEGIN_ENUM(stock, item) \
    ENUM_ITEM(ammo_combat) \
    ENUM_ITEM(ammo_training) \
    ENUM_ITEM(anvil) \
    ENUM_ITEM(armor_feet) \
    ENUM_ITEM(armor_hands) \
    ENUM_ITEM(armor_head) \
    ENUM_ITEM(armor_legs) \
    ENUM_ITEM(armor_shield) \
    ENUM_ITEM(armor_stand) \
    ENUM_ITEM(armor_torso) \
    ENUM_ITEM(ash) \
    ENUM_ITEM(axe) \
    ENUM_ITEM(backpack) \
    ENUM_ITEM(bag) \
    ENUM_ITEM(bag_plant) \
    ENUM_ITEM(barrel) \
    ENUM_ITEM(bed) \
    ENUM_ITEM(bin) \
    ENUM_ITEM(block) \
    ENUM_ITEM(bone) \
    ENUM_ITEM(book_binding) \
    ENUM_ITEM(bookcase) \
    ENUM_ITEM(bucket) \
    ENUM_ITEM(cabinet) \
    ENUM_ITEM(cage) \
    ENUM_ITEM(cage_metal) \
    ENUM_ITEM(chair) \
    ENUM_ITEM(chest) \
    ENUM_ITEM(clay) \
    ENUM_ITEM(cloth) \
    ENUM_ITEM(cloth_nodye) \
    ENUM_ITEM(clothes_feet) \
    ENUM_ITEM(clothes_hands) \
    ENUM_ITEM(clothes_head) \
    ENUM_ITEM(clothes_legs) \
    ENUM_ITEM(clothes_torso) \
    ENUM_ITEM(coal) \
    ENUM_ITEM(coffin) \
    ENUM_ITEM(crafts) \
    ENUM_ITEM(crutch) \
    ENUM_ITEM(die) \
    ENUM_ITEM(door) \
    ENUM_ITEM(drink) \
    ENUM_ITEM(drink_fruit) \
    ENUM_ITEM(drink_plant) \
    ENUM_ITEM(dye) \
    ENUM_ITEM(dye_plant) \
    ENUM_ITEM(dye_seeds) \
    ENUM_ITEM(flask) \
    ENUM_ITEM(floodgate) \
    ENUM_ITEM(food_ingredients) \
    ENUM_ITEM(food_storage) \
    ENUM_ITEM(goblet) \
    ENUM_ITEM(goblinite) \
    ENUM_ITEM(gypsum) \
    ENUM_ITEM(hatch_cover) \
    ENUM_ITEM(hive) \
    ENUM_ITEM(honey) \
    ENUM_ITEM(honeycomb) \
    ENUM_ITEM(jug) \
    ENUM_ITEM(leather) \
    ENUM_ITEM(lye) \
    ENUM_ITEM(meal) \
    ENUM_ITEM(mechanism) \
    ENUM_ITEM(metal_ore) \
    ENUM_ITEM(metal_strand) \
    ENUM_ITEM(milk) \
    ENUM_ITEM(mill_plant) \
    ENUM_ITEM(minecart) \
    ENUM_ITEM(nest_box) \
    ENUM_ITEM(offering_place) \
    ENUM_ITEM(paper) \
    ENUM_ITEM(pedestal) \
    ENUM_ITEM(pick) \
    ENUM_ITEM(pipe_section) \
    ENUM_ITEM(plaster_powder) \
    ENUM_ITEM(potash) \
    ENUM_ITEM(quern) \
    ENUM_ITEM(quire) \
    ENUM_ITEM(quiver) \
    ENUM_ITEM(raw_coke) \
    ENUM_ITEM(raw_fish) \
    ENUM_ITEM(rope) \
    ENUM_ITEM(rough_gem) \
    ENUM_ITEM(screw) \
    ENUM_ITEM(shell) \
    ENUM_ITEM(skull) \
    ENUM_ITEM(slab) \
    ENUM_ITEM(slurry) \
    ENUM_ITEM(slurry_plant) \
    ENUM_ITEM(soap) \
    ENUM_ITEM(splint) \
    ENUM_ITEM(statue) \
    ENUM_ITEM(stepladder) \
    ENUM_ITEM(stone) \
    ENUM_ITEM(table) \
    ENUM_ITEM(tallow) \
    ENUM_ITEM(thread) \
    ENUM_ITEM(thread_plant) \
    ENUM_ITEM(thread_seeds) \
    ENUM_ITEM(toy) \
    ENUM_ITEM(traction_bench) \
    ENUM_ITEM(weapon_melee) \
    ENUM_ITEM(weapon_rack) \
    ENUM_ITEM(weapon_ranged) \
    ENUM_ITEM(weapon_training) \
    ENUM_ITEM(wheelbarrow) \
    ENUM_ITEM(wood) \
    ENUM_ITEM(wool) \
    ENUM_ITEM(written_on_quire) \
END_ENUM(stock, item)

#define BEGIN_ENUM BEGIN_DECLARE_ENUM
#define ENUM_ITEM DECLARE_ENUM_ITEM
#define END_ENUM END_DECLARE_ENUM
STOCKS_ENUMS
#undef BEGIN_ENUM
#undef ENUM_ITEM
#undef END_ENUM

extern struct Watch
{
    std::map<stock_item::item, int32_t> Needed;
    std::map<stock_item::item, int32_t> NeededPerDwarf; // per 100 dwarves, actually
    std::map<stock_item::item, int32_t> WatchStock;
    std::set<stock_item::item> AlsoCount;

    Watch() { reset(); }
    void reset();
    Json::Value to_json();
    bool from_json(Json::Value &, std::string &);
} Watch;
