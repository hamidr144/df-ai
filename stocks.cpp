#include "ai.h"
#include "stocks.h"

#include "modules/Items.h"
#include "modules/Maps.h"

#include "df/general_ref_contains_itemst.h"
#include "df/job_type.h"
#include "df/tile_designation.h"
#include "df/unit_inventory_item.h"
#include "df/general_ref_unit_holderst.h"
#include "df/global_objects.h"
#include "df/item.h"
#include "df/job.h"
#include "df/manager_order.h"
#include "df/specific_ref.h"
#include "df/unit.h"
#include "df/world.h"

REQUIRE_GLOBAL(world);

Stocks::Stocks(AI & ai) :
    ai(ai),
    count_free(),
    count_total()
{
}

Stocks::~Stocks()
{
}

void Stocks::reset()
{
    count_free.clear();
    count_total.clear();
}

command_result Stocks::startup(color_ostream &)
{
    return CR_OK;
}

command_result Stocks::onupdate_register(color_ostream &)
{
    return CR_OK;
}

command_result Stocks::onupdate_unregister(color_ostream &)
{
    return CR_OK;
}

std::string Stocks::status()
{
    auto get = [this](stock_item::item k) -> int32_t
    {
        auto it = count_free.find(k);
        return it == count_free.end() ? -1 : it->second;
    };
    std::ostringstream s;
    s << "stocks: free bed=" << get(stock_item::bed)
      << " chair=" << get(stock_item::chair)
      << " table=" << get(stock_item::table)
      << " door=" << get(stock_item::door)
      << " block=" << get(stock_item::block)
      << " wood=" << get(stock_item::wood)
      << " stone=" << get(stock_item::stone)
      << " food=" << get(stock_item::food_storage)
      << " drink=" << get(stock_item::drink)
      << " meal=" << get(stock_item::meal);
    return s.str();
}

int32_t Stocks::num_needed(stock_item::item key)
{
    int32_t want = 0;
    if (Watch.Needed.count(key))
    {
        want += Watch.Needed.at(key);
    }
    if (Watch.NeededPerDwarf.count(key))
    {
        // NeededPerDwarf is per 100 dwarves.
        want += int32_t(ai.pop.citizen.size()) * Watch.NeededPerDwarf.at(key) / 100;
    }
    if (want == 0 && Watch.WatchStock.count(key))
    {
        want = Watch.WatchStock.at(key);
    }
    return want;
}

bool Stocks::need_more(stock_item::item type)
{
    int32_t want = num_needed(type);
    if (want <= 0)
    {
        return false;
    }
    auto it = count_free.find(type);
    return (it == count_free.end() ? 0 : it->second) < want;
}

bool Stocks::is_item_free(df::item *i, bool allow_nonempty)
{
    // Slim version of the legacy check: flags, job/container/inventory
    // occupancy and position. The legacy fort-entrance walkability
    // heuristic (which needed the global AI pointer) is dropped; an
    // item with a valid position on a non-hidden, non-flooded tile is
    // treated as reachable for this build's purposes.
    if (!i ||
        i->flags.bits.trader ||
        i->flags.bits.construction ||
        i->flags.bits.encased ||
        i->flags.bits.removed ||
        i->flags.bits.forbid ||
        i->flags.bits.dump)
    {
        return false;
    }
    if (i->flags.bits.in_job)
    {
        for (auto ref : i->specific_refs)
        {
            if (ref->type == specific_ref_type::JOB)
            {
                if (ENUM_ATTR(job_type, type, ref->data.job->job_type) != job_type_class::Hauling)
                {
                    return false;
                }
            }
        }
    }
    if (i->flags.bits.container && !allow_nonempty)
    {
        for (auto ir = i->general_refs.begin(); ir != i->general_refs.end(); ir++)
        {
            if (virtual_cast<df::general_ref_contains_itemst>(*ir))
            {
                return false;
            }
        }
    }
    if (i->flags.bits.in_inventory)
    {
        for (auto ir : i->general_refs)
        {
            if (auto u = virtual_cast<df::general_ref_unit_holderst>(ir) ? ir->getUnit() : nullptr)
            {
                for (auto ii : u->inventory)
                {
                    if (ii->item == i && ii->mode != inv_item_role_type::Hauled)
                    {
                        return false;
                    }
                }
            }
        }
    }
    df::coord pos = Items::getPosition(i);
    if (!pos.isValid())
    {
        return false;
    }
    df::tile_designation *td = Maps::getTileDesignation(pos);
    return td && !td->bits.hidden && td->bits.flow_size < 4;
}

namespace
{
// stock_item -> items_other_id bucket for find_free_item(). Only kinds
// actually consumed by plan_construct / Stocks are mapped; unmapped
// kinds return nullptr instead of guessing a bucket.
bool stock_item_other_id(stock_item::item k, df::items_other_id & oidx)
{
    switch (k)
    {
    case stock_item::bed: oidx = items_other_id::BED; return true;
    case stock_item::chair: oidx = items_other_id::CHAIR; return true;
    case stock_item::table: oidx = items_other_id::TABLE; return true;
    case stock_item::door: oidx = items_other_id::DOOR; return true;
    case stock_item::cabinet: oidx = items_other_id::CABINET; return true;
    case stock_item::armor_stand: oidx = items_other_id::ARMORSTAND; return true;
    case stock_item::cage: oidx = items_other_id::CAGE; return true;
    case stock_item::cage_metal: oidx = items_other_id::CAGE; return true;
    case stock_item::block: oidx = items_other_id::BLOCKS; return true;
    case stock_item::stone: oidx = items_other_id::BOULDER; return true;
    case stock_item::wood: oidx = items_other_id::WOOD; return true;
    case stock_item::barrel: oidx = items_other_id::BARREL; return true;
    case stock_item::bucket: oidx = items_other_id::BUCKET; return true;
    case stock_item::mechanism: oidx = items_other_id::TRAPPARTS; return true;
    case stock_item::chest: oidx = items_other_id::BOX; return true;
    // Other furniture kinds (statue, weapon_rack, hatch, gear_assembly,
    // nest_box, offering_place, traction_bench, ...) are deliberately
    // unmapped: their items_other_id names were not verified against
    // the DFHack headers available here, so construction reports
    // "no <kind> available" instead of guessing a bucket.
    default: return false;
    }
}
} // namespace

df::item *Stocks::find_free_item(stock_item::item k)
{
    if (!world)
    {
        return nullptr;
    }
    df::items_other_id oidx;
    if (!stock_item_other_id(k, oidx))
    {
        return nullptr;
    }
    auto & bucket = world->items.other[oidx];
    for (auto *i : bucket)
    {
        if (is_item_free(i))
        {
            return i;
        }
    }
    return nullptr;
}
