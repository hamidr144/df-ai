#pragma once

#include "dfhack_shared.h"
#include "room.h"

#include "df/items_other_id.h"
#include "df/job_type.h"
#include "df/manager_order_template.h"

class AI;
struct room;

#include "watch.h"

// slim, synchronous, map-API-only Stocks.
// Counts free/total items from world->items, finds free building
// materials, plants farmplots directly and queues manager orders by
// writing world->manager_orders directly. No ExclusiveCallback /
// viewscreen replay, no trade, forge, equipment or slab systems.
class Stocks
{
    AI & ai;

public:
    std::map<stock_item::item, int32_t> count_free;
    std::map<stock_item::item, int32_t> count_total;

public:
    Stocks(AI & ai);
    ~Stocks();

    void reset();
    command_result startup(color_ostream & out);
    command_result onupdate_register(color_ostream & out);
    command_result onupdate_unregister(color_ostream & out);

    std::string status();

    // Recounts the tracked stock_item keys from world->items.other,
    // then replenishes basic furniture/materials via manager orders.
    void update(color_ostream & out);

    int32_t num_needed(stock_item::item key);
    bool need_more(stock_item::item type);

    static bool is_item_free(df::item *i, bool allow_nonempty = false);
    // First free item of the given kind (world->items.other bucket).
    // Returns nullptr when none is free; never designates a job.
    df::item *find_free_item(stock_item::item k);

    int32_t count_manager_orders(color_ostream & out, const df::manager_order_template & tmpl);
    // Directly appends a manager_order copied from tmpl to
    // world->manager_orders (no UI). No-op for amount <= 0 or no world.
    void add_manager_order(color_ostream & out, const df::manager_order_template & tmpl, int32_t amount = 1);

    // Queues basic needs (beds, chairs, tables, doors, blocks,
    // barrels, buckets) up to Watch.Needed, de-duplicated against
    // existing manager orders. Called from update().
    void queue_basic_needs(color_ostream & out);

    // Sets all four seasons of a completed farmplot building to the
    // first edible/drink plant available for its biome. No-op when the
    // building is missing or not fully built.
    void farmplot(color_ostream & out, room *r);

    // Marks up to 3 unmarked, revealed trees for chopping when free
    // wood is below the target. Workshop furniture orders cancel
    // with "Needs logs" without a wood supply; only the embark
    // wagon's logs are available until trees are designated.
    void designate_trees(color_ostream & out);

    // Trade predicates used by trade_manager.cpp.
    bool willing_to_trade_item(color_ostream & out, df::item *item, bool checkContainer = true);
    bool want_trader_item(color_ostream & out, df::item *item, const std::vector<df::item *> & already_want);
    bool want_trader_item_more(df::item *a, df::item *b);
};
