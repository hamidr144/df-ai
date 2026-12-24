#pragma once

#include "exclusive_callback.h"
#include "room.h"

#include "df/biome_type.h"
#include "df/items_other_id.h"
#include "df/job_material_category.h"
#include "df/job_skill.h"
#include "df/job_type.h"
#include "df/manager_order_template.h"
#include "df/material_flags.h"
#include "df/tool_uses.h"

namespace df
{
    struct itemdef_toolst;
    struct manager_order;
}

class AI;
struct OnupdateCallback;
struct room;

#include "watch.h"

class ManagerOrderExclusive : public ExclusiveCallback
{
public:
    AI & ai;
    df::manager_order_template tmpl;
    int32_t amount;
    std::string search_word;

    ManagerOrderExclusive(AI & ai, const df::manager_order_template & tmpl, int32_t amount);
    virtual void Run(color_ostream & out);
};

class Stocks
{
    AI & ai;
public:
    std::map<stock_item::item, int32_t> count_free;
    std::map<stock_item::item, int32_t> count_total;
    std::map<stock_item::item, std::map<int16_t, std::pair<int32_t, int32_t>>> count_subtype;
    std::map<stock_item::item, std::ostringstream> act_reason;
    std::map<int32_t, int32_t> ingots;
private:
    OnupdateCallback *onupdate_handle;
    std::vector<stock_item::item> updating;
    std::vector<stock_item::item> updating_count;
    size_t lastupdating;
    std::map<std::pair<uint8_t, int32_t>, size_t> farmplots;
    std::map<int32_t, size_t> seeds;
    std::map<int32_t, size_t> plants;
    int32_t last_unforbidall_year;
    int32_t last_managerstall;
    df::job_type last_managerorder;
    bool updating_seeds;
    bool updating_plants;
    bool updating_corpses;
    bool updating_slabs;
    bool updating_ingots;
    std::vector<room *> updating_farmplots;
    std::set<df::coord, std::function<bool(df::coord, df::coord)>> last_treelist;
    df::coord last_cutpos;
    int32_t cut_wait_counter;
    int32_t last_warn_food_year;

    std::map<int32_t, int16_t> drink_plants;
    std::map<int32_t, int16_t> drink_fruits;
    std::map<int32_t, int16_t> thread_plants;
    std::map<int32_t, int16_t> mill_plants;
    std::map<int32_t, int16_t> bag_plants;
    std::map<int32_t, int16_t> dye_plants;
    std::map<int32_t, int16_t> slurry_plants;
    std::map<int32_t, int16_t> grow_plants;
    std::map<int32_t, int16_t> milk_creatures;
    std::set<int32_t> clay_stones;
    std::map<int32_t, std::string> raw_coke;
    std::map<std::string, int32_t> raw_coke_inv;

public:
    std::map<df::material_flags, std::set<int32_t>> metal_pref;
    std::vector<std::set<int32_t>> simple_metal_ores;

private:
    std::set<std::tuple<farm_type::type, df::biome_type, int8_t>> complained_about_no_plants;
    bool cant_pickaxe;

public:
    Stocks(AI & ai);
    ~Stocks();

    struct find_item_info;

    void reset();
    command_result startup(color_ostream & out);
    command_result onupdate_register(color_ostream & out);
    command_result onupdate_unregister(color_ostream & out);

    std::string status();
    void report(std::ostream & out, bool html);

    void update(color_ostream & out);
    void update_kitchen(color_ostream & out);
    void update_plants(color_ostream & out);
    void count_seeds(color_ostream & out);
    void count_plants(color_ostream & out);
    void update_corpses(color_ostream & out);
    void update_slabs(color_ostream & out);
    void update_ingots(color_ostream & out);

    int32_t num_needed(stock_item::item key);
    int16_t min_subtype_for_item(stock_item::item what);
    void act(color_ostream & out, stock_item::item key);
    void count_stocks(color_ostream & out, stock_item::item k);
    void count_stocks_subtype(color_ostream & out, stock_item::item k, find_item_info & helper);

    void queue_need(color_ostream & out, stock_item::item what, int32_t amount, std::ostream & reason);
    void queue_need_weapon(color_ostream & out, stock_item::item stock_item, int32_t needed, std::ostream & reason, df::job_skill skill = job_skill::NONE, bool training = false, bool ranged = false, bool digger = false);
    void queue_need_armor(color_ostream & out, stock_item::item what, std::ostream & reason);
    void queue_need_ammo(color_ostream & out, std::ostream & reason);
    void queue_need_anvil(color_ostream & out, std::ostream & reason);
    void queue_need_cage(color_ostream & out, std::ostream & reason);
    bool queue_need_forge(color_ostream & out, df::material_flags preference, int32_t bars_per_item, stock_item::item item, df::job_type job, std::function<bool(const std::map<int32_t, int32_t> & potential_bars, const std::map<int32_t, int32_t> & actual_bars, int32_t & chosen_type)> decide, std::ostream & reason, df::item_type item_type = item_type::NONE, int16_t item_subtype = -1, int32_t items_created_per_job = 1);
    void queue_need_clothes(color_ostream & out, stock_item::item what, std::ostream & reason);
    void queue_use(color_ostream & out, stock_item::item what, int32_t amount, std::ostream & reason);
    void queue_use_gems(color_ostream & out, int32_t amount, std::ostream & reason);
    void queue_use_metal_ore(color_ostream & out, int32_t amount, std::ostream & reason);
    void queue_use_raw_coke(color_ostream & out, int32_t amount, std::ostream & reason);

    std::set<df::coord, std::function<bool(df::coord, df::coord)>> tree_list();
    df::coord cuttrees(color_ostream & out, int32_t amount, std::ostream & reason);

    static bool is_item_free(df::item *i, bool allow_nonempty = false);
    bool is_metal_ore(int32_t i);
    bool is_metal_ore(df::item *i);
    std::string is_raw_coke(int32_t i);
    std::string is_raw_coke(df::item *i);
    bool is_gypsum(int32_t i);
    bool is_gypsum(df::item *i);

    void update_simple_metal_ores(color_ostream & out);
    int32_t may_forge_bars(color_ostream & out, int32_t mat_index, std::ostream & reason, int32_t div = 1, bool dry_run = false);

    int32_t count_manager_orders_matcat(const df::job_material_category & matcat, df::job_type order = job_type::NONE);
    int32_t count_manager_orders(color_ostream & out, const df::manager_order_template & tmpl);
    void add_manager_order(color_ostream & out, const df::manager_order_template & tmpl, int32_t amount = 1);
    void add_manager_order(color_ostream & out, const df::manager_order_template & tmpl, int32_t amount, std::ostream & reason);

    struct find_item_info
    {
        find_item_info(df::items_other_id oidx) : find_item_info(oidx, [](df::item *) -> bool { return true; })
        {
        }
        find_item_info(df::items_other_id oidx, std::function<bool(df::item *)> pred) : find_item_info(oidx, pred, &default_count)
        {
        }
        find_item_info(df::items_other_id oidx, std::function<bool(df::item *)> pred, std::function<int32_t(int32_t &, df::item *)> count) : find_item_info(oidx, pred, count, [](df::item *i) -> bool { return is_item_free(i); })
        {
        }
        find_item_info(df::items_other_id oidx, std::function<bool(df::item *)> pred, std::function<int32_t(int32_t &, df::item *)> count, std::function<bool(df::item *)> free) : oidx(oidx), pred(pred), free(free), do_count(count), init_count(-1), subtypes(), count_min_subtype(false)
        {
        }
        find_item_info(df::items_other_id oidx, std::function<bool(df::item *)> pred, std::function<int32_t(int32_t &, df::item *)> count, std::function<bool(df::item *)> free, const std::set<int16_t> & subtypes, bool count_min_subtype = true) : oidx(oidx), pred(pred), free(free), do_count(count), init_count(-1), subtypes(subtypes), count_min_subtype(count_min_subtype)
        {
        }

        const df::items_other_id oidx;
        const std::function<bool(df::item *)> pred;
        int32_t count(df::item *i)
        {
            return do_count(init_count, i);
        }
        const std::function<bool(df::item *)> free;

        static int32_t default_count(int32_t &, df::item *);
    private:
        const std::function<int32_t(int32_t &, df::item *)> do_count;
        int32_t init_count;

    public:
        const std::set<int16_t> subtypes;
        const bool count_min_subtype;
    };
    df::item *find_free_item(stock_item::item k);
    find_item_info find_item_helper(stock_item::item k);
    find_item_info find_item_helper_weapon(df::job_skill skill = job_skill::NONE, bool training = false, bool ranged = false);
    find_item_info find_item_helper_digger(df::job_skill skill = job_skill::NONE, bool training = false);
    find_item_info find_item_helper_ammo(df::job_skill skill = job_skill::NONE, bool training = false, bool metal = true);
    find_item_info find_item_helper_armor(df::items_other_id oidx);
    find_item_info find_item_helper_clothes(df::items_other_id oidx);
    find_item_info find_item_helper_tool(df::tool_uses use, std::function<bool(df::itemdef_toolst *)> pred = [](df::itemdef_toolst *) -> bool { return true; });

    void farmplot(color_ostream & out, room *r, bool initial = true);
    void queue_slab(color_ostream & out, int32_t histfig_id);

    bool need_more(stock_item::item type);

    bool willing_to_trade_item(color_ostream & out, df::item *item, bool checkContainer = true);
    bool want_trader_item(color_ostream & out, df::item *item, const std::vector<df::item *> & already_want);
    bool want_trader_item_more(df::item *a, df::item *b);
};
