#include "ai.h"
#include "stocks.h"

#include "df/building.h"
#include "df/global_objects.h"
#include "df/manager_order.h"
#include "df/manager_order_template.h"
#include "df/workshop_type.h"
#include "df/world.h"

REQUIRE_GLOBAL(world);

namespace
{
bool template_equals(const df::manager_order *a, const df::manager_order_template *b)
{
    return a->job_type == b->job_type &&
        a->reaction_name == b->reaction_name &&
        a->item_type == b->item_type &&
        a->item_subtype == b->item_subtype &&
        a->mat_type == b->mat_type &&
        a->mat_index == b->mat_index &&
        a->material_category.whole == b->material_category.whole;
}
} // namespace

int32_t Stocks::count_manager_orders(color_ostream &, const df::manager_order_template & tmpl)
{
    if (!world)
    {
        return 0;
    }
    int32_t amount = 0;
    for (auto mo : world->manager_orders.all)
    {
        if (template_equals(mo, &tmpl))
        {
            amount += mo->amount_left;
        }
    }
    return amount;
}

void Stocks::add_manager_order(color_ostream & out, const df::manager_order_template & tmpl, int32_t amount)
{
    if (!world || amount <= 0)
    {
        return;
    }
    // Direct world manipulation: no viewscreen / ExclusiveCallback.
    // The game picks up new orders from world->manager_orders.all on its
    // next manager tick; if the order is not accepted (e.g. no
    // suitable workshop yet) it simply stays queued and is visible
    // in count_manager_orders(), so we do not fake completion.
    df::manager_order *mo = new df::manager_order();
    mo->id = world->manager_orders.manager_order_next_id++;
    mo->job_type = tmpl.job_type;
    mo->reaction_name = tmpl.reaction_name;
    mo->item_type = tmpl.item_type;
    mo->item_subtype = tmpl.item_subtype;
    mo->mat_type = tmpl.mat_type;
    mo->mat_index = tmpl.mat_index;
    mo->material_category = tmpl.material_category;
    mo->amount_left = amount;
    mo->amount_total = amount;
    mo->frequency = df::workquota_frequency_type::OneTime;
    world->manager_orders.all.push_back(mo);
    ai.debug(out, "queued manager order (x" + std::to_string(amount) + ") job_type=" +
                  std::to_string(int32_t(mo->job_type)));
}

void Stocks::queue_basic_needs(color_ostream & out)
{
    if (!world)
    {
        return;
    }
    struct Need
    {
        stock_item::item key;
        df::job_type job_type;
        bool wood;
    };
    const Need needs[] = {
        { stock_item::bed, job_type::ConstructBed, true },
        { stock_item::chair, job_type::ConstructThrone, true },
        { stock_item::table, job_type::ConstructTable, true },
        { stock_item::door, job_type::ConstructDoor, true },
        { stock_item::cabinet, job_type::ConstructCabinet, true },
        { stock_item::barrel, job_type::MakeBarrel, true },
        { stock_item::bucket, job_type::MakeBucket, true },
    };
    for (auto n : needs)
    {
        int32_t want = num_needed(n.key);
        if (want <= 0)
        {
            continue;
        }
        auto free_it = count_free.find(n.key);
        int32_t have = free_it == count_free.end() ? 0 : free_it->second;
        df::manager_order_template tmpl;
        tmpl.job_type = n.job_type;
        tmpl.item_type = item_type::NONE;
        tmpl.item_subtype = -1;
        // mat_type must be -1 (any material) when only
        // material_category is set: mat_type=0 means inorganic, so a
        // wood-category order with mat_type=0 generates no jobs at
        // all (verified live 24 Dec 2026). mat_type=1 is worse: the
        // game resolves it to the specific material amber, so jobs
        // cancel with "Needs amber logs".
        tmpl.mat_type = -1;
        tmpl.mat_index = -1;
        if (n.wood)
        {
            tmpl.material_category.bits.wood = 1;
        }
        int32_t already = count_manager_orders(out, tmpl);
        int32_t missing = want - have - already;
        if (missing > 0)
        {
            add_manager_order(out, tmpl, missing);
        }
    }
    // Drink: brew from whichever drink-capable crop is freer,
    // plant or growth. Only once a Still building exists; the order
    // is de-duplicated against existing orders for that reaction.
    // The reaction itself resolves its reagents (plant/growth plus
    // barrel or food storage), so the template needs no input list.
    if (ai.find_room(room_type::workshop, [](room *r) -> bool
        {
            if (r->workshop_type != workshop_type::Still)
            {
                return false;
            }
            auto bld = r->dfbuilding();
            return bld && bld->getBuildStage() == bld->getMaxBuildStage();
        }))
    {
        int32_t want = num_needed(stock_item::drink);
        auto have_it = count_free.find(stock_item::drink);
        int32_t have = have_it == count_free.end() ? 0 : have_it->second;
        const std::pair<stock_item::item, const char *> options[] = {
            { stock_item::drink_plant, "BREW_DRINK_FROM_PLANT" },
            { stock_item::drink_fruit, "BREW_DRINK_FROM_PLANT_GROWTH" },
        };
        int32_t best_score = -1;
        const char *best_reaction = nullptr;
        int32_t best_already = 0;
        for (auto & opt : options)
        {
            df::manager_order_template count_tmpl;
            count_tmpl.job_type = job_type::CustomReaction;
            count_tmpl.reaction_name = opt.second;
            count_tmpl.item_type = item_type::NONE;
            count_tmpl.item_subtype = -1;
            count_tmpl.mat_type = -1;
            count_tmpl.mat_index = -1;
            auto free_it = count_free.find(opt.first);
            int32_t free_count = free_it == count_free.end() ? 0 : free_it->second;
            int32_t already = count_manager_orders(out, count_tmpl);
            if (free_count > 0 && free_count - already > best_score)
            {
                best_score = free_count - already;
                best_reaction = opt.second;
                best_already = already;
            }
        }
        if (best_reaction)
        {
            int32_t missing = want - have - best_already;
            if (missing > 0)
            {
                df::manager_order_template tmpl;
                tmpl.job_type = job_type::CustomReaction;
                tmpl.reaction_name = best_reaction;
                tmpl.item_type = item_type::NONE;
                tmpl.item_subtype = -1;
                tmpl.mat_type = -1;
                tmpl.mat_index = -1;
                add_manager_order(out, tmpl, (missing + 4) / 5); // 5 drink per plant
            }
        }
    }
    // Meals: prepare easy meals (PrepareMeal, mat_type=2 = two
    // ingredients per job) only once a Kitchen building exists.
    // Gate on raw food so orders do not pile up while the farm is
    // still producing; de-duplicated against existing orders.
    if (ai.find_room(room_type::workshop, [](room *r) -> bool
        {
            if (r->workshop_type != workshop_type::Kitchen)
            {
                return false;
            }
            auto bld = r->dfbuilding();
            return bld && bld->getBuildStage() == bld->getMaxBuildStage();
        }))
    {
        int32_t want = num_needed(stock_item::meal);
        auto have_it = count_free.find(stock_item::meal);
        int32_t have = have_it == count_free.end() ? 0 : have_it->second;
        auto food_it = count_free.find(stock_item::food_storage);
        int32_t food = food_it == count_free.end() ? 0 : food_it->second;
        // ANY_GOOD_FOOD includes the meals counted above; the
        // remainder is raw, cookable food.
        int32_t raw = food - have;
        if (want > 0 && raw >= 2)
        {
            df::manager_order_template tmpl;
            tmpl.job_type = job_type::PrepareMeal;
            tmpl.item_type = item_type::NONE;
            tmpl.item_subtype = -1;
            tmpl.mat_type = 2; // easy meal: 2 ingredients per job
            tmpl.mat_index = -1;
            int32_t missing = want - have - count_manager_orders(out, tmpl);
            // One job makes one meal; never queue more meals than
            // the raw food on hand can supply.
            missing = std::min(missing, raw / 2);
            if (missing > 0)
            {
                add_manager_order(out, tmpl, missing);
            }
        }
    }
    // Stone blocks: prefer stone, fall back to wood when no stone.
    {
        df::manager_order_template tmpl;
        tmpl.job_type = job_type::ConstructBlocks;
        tmpl.item_type = item_type::NONE;
        tmpl.item_subtype = -1;
        tmpl.mat_type = 0;
        tmpl.mat_index = -1;
        auto stone_it = count_free.find(stock_item::stone);
        if (stone_it != count_free.end() && stone_it->second > 0)
        {
            tmpl.mat_type = 0;
            tmpl.mat_index = -1;
        }
        else
        {
            // Wood fallback: mat_type=-1 with the wood category, as
            // above (mat_type=0 would demand inorganic wood).
            tmpl.mat_type = -1;
            tmpl.material_category.bits.wood = 1;
        }
        int32_t want = num_needed(stock_item::block);
        if (want > 0)
        {
            auto free_it = count_free.find(stock_item::block);
            int32_t have = free_it == count_free.end() ? 0 : free_it->second;
            int32_t missing = want - have - count_manager_orders(out, tmpl);
            if (missing > 0)
            {
                // Blocks are produced 4 per job in DF.
                add_manager_order(out, tmpl, (missing + 3) / 4);
            }
        }
    }
}
