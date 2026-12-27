#include "ai.h"
#include "population.h"
#include "stocks.h"

#include "modules/Items.h"

#include "df/building_tradedepotst.h"
#include "df/caravan_state.h"
#include "df/entity_position.h"
#include "df/entity_position_assignment.h"
#include "df/global_objects.h"
#include "df/historical_entity.h"
#include "df/historical_figure.h"
#include "df/item.h"
#include "df/job.h"
#include "df/job_type.h"
#include "df/plotinfost.h"
#include "df/unit.h"
#include "df/world.h"

REQUIRE_GLOBAL(plotinfo);
REQUIRE_GLOBAL(world);

// Trade, direct-state marking + broker request only.
//
// No direct negotiation API exists in DFHack 53, so negotiation
// is deferred: the player still drives the trade screen and the
// goods exchange. This pass therefore only (a) requests a trader
// at a built depot, (b) reports on the TRADE-position broker,
// and (c) marks willing items for trade with a caravan that is
// AtDepot. Depot construction stays plan-driven (generic01_depot
// via plan_setup); nothing here builds a depot or drives a
// viewscreen. The want-side predicates in stocks_trade.cpp are
// negotiation-side only and are currently unused here.
//
// Throttled like Population::update_military: gated on
// config.trade first, then acts only every 100th enabled pass.
void Population::update_trading(color_ostream & out)
{
    if (!config.trade)
    {
        return;
    }

    ++trading_counter;
    if (trading_counter > 1000000)
    {
        // Reset to 1, not 0, so this reset pass does not act
        // again on the % 100 == 0 check below.
        trading_counter = 1;
    }
    if ((trading_counter % 100) != 0)
    {
        return;
    }

    if (!Core::getInstance().isMapLoaded() || !Core::getInstance().isWorldLoaded() || !world || !plotinfo || !plotinfo->main.fortress_entity)
    {
        return;
    }
    df::historical_entity *fort = plotinfo->main.fortress_entity;

    // First AtDepot caravan only. Approaching caravans are a
    // wait, never a reason to mark; with no caravans at all
    // there is nothing to do.
    df::caravan_state *caravan = nullptr;
    bool any_approaching = false;
    for (auto *candidate : plotinfo->caravans)
    {
        if (!candidate)
        {
            continue;
        }
        if (candidate->trade_state == df::caravan_state::T_trade_state::AtDepot)
        {
            caravan = candidate;
            break;
        }
        if (candidate->trade_state == df::caravan_state::T_trade_state::Approaching)
        {
            any_approaching = true;
        }
    }
    if (!caravan)
    {
        if (any_approaching)
        {
            ai.debug(out, "[trade] Waiting for traders...");
        }
        return;
    }

    // Depot: plan-driven room, fully built only. markForTrade
    // itself also refuses an unfinished depot, but checking
    // here avoids requesting a trader for a depot that is not
    // ready to receive goods.
    room *r = ai.find_room(room_type::tradedepot);
    if (!r)
    {
        ai.debug(out, "[trade] No trade depot room in the plan.");
        return;
    }
    df::building_tradedepotst *bld = virtual_cast<df::building_tradedepotst>(r->dfbuilding());
    if (!bld || bld->getBuildStage() < bld->getMaxBuildStage())
    {
        ai.debug(out, "[trade] Trade depot is not built yet.");
        return;
    }

    if (!bld->trade_flags.bits.trader_requested)
    {
        // Raw trade_flags write: no DFHack wrapper exists for
        // this, and it is unproven until the Windows scenario
        //. anyone_can_trade is deliberately left
        // alone: only a broker is requested.
        bld->trade_flags.bits.trader_requested = true;
        ai.debug(out, "[trade] Requested broker at depot.");
        // Let the game dispatch the TradeAtDepot job; do not
        // mark in the same pass.
        return;
    }

    // Broker discovery, read-only. No DFHack API appoints a
    // position holder, so an unfilled TRADE position is a
    // failure to wait out, not something to invent: return
    // before marking, as the legacy code did.
    df::entity_position *broker_pos = nullptr;
    for (auto *pos : fort->positions.own)
    {
        if (pos && pos->responsibilities[entity_position_responsibility::TRADE])
        {
            broker_pos = pos;
            break;
        }
    }
    if (!broker_pos)
    {
        ai.debug(out, "[trade] Could not find broker position!");
        return;
    }

    df::entity_position_assignment *broker_assignment = nullptr;
    for (auto *asn : fort->positions.assignments)
    {
        if (asn && asn->position_id == broker_pos->id)
        {
            broker_assignment = asn;
            break;
        }
    }
    if (!broker_assignment || broker_assignment->histfig < 0)
    {
        ai.debug(out, "[trade] Could not find broker assignment!");
        return;
    }

    df::historical_figure *broker_hf = df::historical_figure::find(broker_assignment->histfig);
    if (!broker_hf)
    {
        ai.debug(out, "[trade] Could not find broker!");
        return;
    }

    df::unit *broker = df::unit::find(broker_hf->unit_id);
    if (!broker)
    {
        ai.debug(out, "[trade] Could not find broker unit!");
        return;
    }

    if (!broker->job.current_job || broker->job.current_job->job_type != job_type::TradeAtDepot)
    {
        ai.debug(out, "[trade] Waiting for the broker to do the TradeAtDepot job: " + AI::describe_unit(broker));
        return;
    }

    // Marking. world->items.all is the complete item list
    // (world->items.other is only per-kind buckets, and items
    // has no .active list). Duplicate-marking guard: this is
    // the guard Items::markForTrade itself relies on --
    // Job::attachJobItem refuses an item whose in_job flag is
    // set, and Items::canTrade refuses in_job items and items
    // already carrying a JOB specific_ref. Skip in_job items
    // up front so a second throttled pass does not re-issue a
    // BringItemToDepot job for an item already on its way.
    for (auto *item : world->items.all)
    {
        if (!item || item->flags.bits.in_job)
        {
            continue;
        }
        if (!Items::canTrade(item))
        {
            continue;
        }
        // Default checkContainer=true preserves container
        // semantics: a container holding a non-tradeable item
        // is not marked.
        if (!ai.stocks.willing_to_trade_item(out, item))
        {
            continue;
        }
        if (Items::markForTrade(item, bld))
        {
            std::string desc;
            item->getItemDescription(&desc, 0);
            ai.debug(out, "[trade] Marked item for trade at depot: " + desc);
        }
    }
}
