#include "ai.h"
#include "plan.h"
#include "stocks.h"

#include "modules/Buildings.h"
#include "modules/Job.h"
#include "modules/Maps.h"

#include "df/building.h"
#include "df/building_actual.h"
#include "df/building_design.h"
#include "df/building_stockpilest.h"
#include "df/building_type.h"
#include "df/general_ref_building_holderst.h"
#include "df/global_objects.h"
#include "df/item.h"
#include "df/job.h"
#include "df/map_block.h"
#include "df/tile_building_occ.h"
#include "df/tile_designation.h"
#include "df/tile_occupancy.h"
#include "df/trap_type.h"
#include "df/world.h"

REQUIRE_GLOBAL(world);
REQUIRE_GLOBAL(building_next_id);

namespace
{
// Trade depots are actual buildings with no material requirements.
// Buildings::constructWithItems() rejects an empty item list for
// them (needsItems() is true for actual buildings other than
// farmplots and dirt roads) and Buildings::constructAbstract()
// rejects actual buildings, so neither exported helper can queue
// one. Replicate the link-for-construct path used by
// constructWithItems() minus the items: check the tiles, link the
// building, queue a plain ConstructBuilding job at its centre,
// and create a design if the type needs one. All fallible steps
// run before the building is linked, so a failure leaves no
// orphaned building behind.
bool construct_tradedepot(df::building *bld)
{
    if (!bld || bld->id != -1 || !building_next_id)
    {
        return false;
    }
    auto size = Buildings::getSize(bld);
    if (!Buildings::checkFreeTiles(size.first, size.second, bld, false, true, false, false))
    {
        return false;
    }
    auto *ref = df::allocate<df::general_ref_building_holderst>();
    if (!ref)
    {
        return false;
    }
    auto *job = df::allocate<df::job>();
    if (!job)
    {
        return false;
    }

    for (int16_t x = bld->x1; x <= bld->x2; x++)
    {
        for (int16_t y = bld->y1; y <= bld->y2; y++)
        {
            if (!Maps::getTileBlock(df::coord(x, y, bld->z)))
            {
                return false;
            }
        }
    }

    ref->building_id = (*building_next_id)++;
    bld->id = ref->building_id;
    world->buildings.all.push_back(bld);
    bld->categorize(true);
    if (bld->isSettingOccupancy())
    {
        for (int16_t x = bld->x1; x <= bld->x2; x++)
        {
            for (int16_t y = bld->y1; y <= bld->y2; y++)
            {
                df::map_block *block = Maps::getTileBlock(df::coord(x, y, bld->z));
                df::coord2d btile = df::coord2d(df::coord(x, y, bld->z)) & 15;
                block->designation[btile.x][btile.y].bits.dig = tile_dig_designation::No;
                block->occupancy[btile.x][btile.y].bits.building = tile_building_occ::Planned;
                block->flags.bits.update_liquid = true;
                block->flags.bits.update_liquid_twice = true;
            }
        }
    }
    Job::checkBuildingsNow();

    job->job_type = df::job_type::ConstructBuilding;
    job->pos = df::coord(bld->centerx, bld->centery, bld->z);
    job->mat_type = bld->mat_type;
    job->mat_index = bld->mat_index;
    job->general_refs.push_back(ref);
    bld->jobs.push_back(job);
    Job::linkIntoWorld(job);

    if (bld->needsDesign())
    {
        if (auto *act = virtual_cast<df::building_actual>(bld))
        {
            act->design = new df::building_design();
            act->design->flags.bits.rough = false;
        }
    }
    return true;
}

// First free building material among blocks, boulders, then wood.
// Workshops accept any of the three (legacy behaviour); furnaces
// only boulders (fire-safe) per the legacy try_construct_furnace.
df::item *find_build_material(AI & ai, bool stone_only)
{
    if (df::item *i = ai.stocks.find_free_item(stock_item::block))
    {
        return i;
    }
    if (df::item *i = ai.stocks.find_free_item(stock_item::stone))
    {
        return i;
    }
    if (!stone_only)
    {
        return ai.stocks.find_free_item(stock_item::wood);
    }
    return nullptr;
}

// Queue a 1x1 furniture building from a free stock item. Returns
// true only when Buildings::allocInstance + constructWithItems
// succeeded; the caller records f->bld_id for stage verification.
bool queue_furniture(AI & ai, color_ostream & out, room *r, furniture *f,
                     df::building_type btype, int subtype, stock_item::item kind)
{
    df::coord t = r->min + f->pos;
    if (!Maps::isValidTilePos(t.x, t.y, t.z) || !Maps::getTileType(t))
    {
        return false;
    }
    auto occ = Maps::getTileOccupancy(t);
    if (occ && occ->bits.building != tile_building_occ::None)
    {
        return false; // already occupied (built or queued)
    }
    df::item *itm = ai.stocks.find_free_item(kind);
    if (!itm)
    {
        return false;
    }
    df::building *bld = Buildings::allocInstance(t, btype, subtype);
    if (!bld)
    {
        return false;
    }
    if (!Buildings::setSize(bld, df::coord(1, 1, 1)))
    {
        delete bld;
        return false;
    }
    std::vector<df::item *> item;
    item.push_back(itm);
    if (!Buildings::constructWithItems(bld, item))
    {
        delete bld;
        return false;
    }
    f->bld_id = bld->id;
    if (f->makeroom)
    {
        r->bld_id = bld->id;
    }
    ai.debug(out, "queued furniture " + AI::describe_furniture(f) + " in " + AI::describe_room(r));
    return true;
}

void stockpile_list_for(room *r, df::stockpile_list & out_list)
{
    // Legacy mapping; used only to document intent. The direct
    // stockpile creation below uses Buildings::allocInstance with
    // default settings (all categories enabled) because the DFHack
    // stockpile_settings field layout was not verified against the
    // available headers; restricting categories via the UI is
    // excluded in this build.
    switch (r->stockpile_type)
    {
    case stockpile_type::animals: out_list = stockpile_list::Animals; break;
    case stockpile_type::food: out_list = stockpile_list::Food; break;
    case stockpile_type::weapons: out_list = stockpile_list::Weapons; break;
    case stockpile_type::armor: out_list = stockpile_list::Armor; break;
    case stockpile_type::furniture: out_list = stockpile_list::Furniture; break;
    case stockpile_type::corpses: out_list = stockpile_list::Corpses; break;
    case stockpile_type::refuse: out_list = stockpile_list::Refuse; break;
    case stockpile_type::wood: out_list = stockpile_list::Wood; break;
    case stockpile_type::stone: out_list = stockpile_list::Stone; break;
    case stockpile_type::gems: out_list = stockpile_list::Gems; break;
    case stockpile_type::bars_blocks: out_list = stockpile_list::BarsBlocks; break;
    case stockpile_type::cloth: out_list = stockpile_list::Cloth; break;
    case stockpile_type::leather: out_list = stockpile_list::Leather; break;
    case stockpile_type::ammo: out_list = stockpile_list::Ammo; break;
    case stockpile_type::coins: out_list = stockpile_list::Coins; break;
    case stockpile_type::finished_goods: out_list = stockpile_list::Goods; break;
    case stockpile_type::sheets: out_list = stockpile_list::Sheet; break;
    case stockpile_type::fresh_raw_hide: out_list = stockpile_list::Refuse; break;
    default: out_list = stockpile_list::AdditionalOptions; break;
    }
}
} // namespace

bool Plan::construction_complete(room *r) const
{
    if (!r)
    {
        return false;
    }
    // Rooms with no primary building in this build (bedrooms,
    // dining halls, noblerooms, corridors, ...) are "complete" for
    // primary-building purposes; furniture_complete() still gates
    // the finished status.
    bool has_primary = r->type == room_type::stockpile || r->type == room_type::workshop ||
                       r->type == room_type::furnace || r->type == room_type::farmplot ||
                       r->type == room_type::tradedepot;
    if (!has_primary)
    {
        return true;
    }
    if (r->bld_id < 0 || !world)
    {
        return false;
    }
    df::building *bld = df::building::find(r->bld_id);
    return bld && bld->getBuildStage() == bld->getMaxBuildStage();
}

bool Plan::furniture_complete(room *r) const
{
    if (!r)
    {
        return false;
    }
    for (auto *f : r->layout)
    {
        if (f->type == layout_type::none || f->ignore)
        {
            continue;
        }
        if (f->bld_id < 0)
        {
            return false;
        }
        df::building *bld = df::building::find(f->bld_id);
        if (!bld || bld->getBuildStage() != bld->getMaxBuildStage())
        {
            return false;
        }
    }
    return true;
}

bool Plan::construct_room(color_ostream & out, room *r, std::ostream & reason)
{
    if (!r || !world || r->status != room_status::dug)
    {
        reason << "room is not dug";
        return false;
    }
    if (r->bld_id >= 0)
    {
        if (df::building::find(r->bld_id))
        {
            return true; // already queued/built; progress_construction verifies stage
        }
        // The building vanished (e.g. its construction was cancelled
        // and DF removed it). Forget the stale id so this room is
        // rebuilt instead of staying `dug` forever (region56: three
        // Kitchens and the Carpenters workshop disappeared after
        // being built; only the Still survived).
        ai.debug(out, "primary building vanished, rebuilding: " + AI::describe_room(r));
        r->bld_id = -1;
    }
    std::ostringstream discard;
    if (!r->constructions_done(discard))
    {
        reason << "constructions (walls/floors) not done: " << discard.str();
        return false;
    }
    df::building *bld = nullptr;
    switch (r->type)
    {
    case room_type::stockpile:
    {
        df::stockpile_list wanted;
        stockpile_list_for(r, wanted);
        (void)wanted;
        bld = Buildings::allocInstance(r->min, building_type::Stockpile);
        if (!bld)
        {
            reason << "allocInstance(Stockpile) failed";
            return false;
        }
        if (!Buildings::setSize(bld, r->size()))
        {
            delete bld;
            reason << "setSize(Stockpile) failed";
            return false;
        }
        // Stockpiles are abstract buildings: constructWithItems()
        // throws (needsItems() is true for concrete buildings only),
        // so use constructAbstract() for them.
        if (!Buildings::constructAbstract(bld))
        {
            delete bld;
            reason << "constructAbstract(Stockpile) failed";
            return false;
        }
        break;
    }
    case room_type::workshop:
    {
        if (r->workshop_type == workshop_type::NONE)
        {
            reason << "workshop has no type";
            return false;
        }
        df::item *mat = find_build_material(ai, false);
        if (!mat)
        {
            reason << "no free block, boulder or wood for workshop";
            return false;
        }
        bld = Buildings::allocInstance(r->min, building_type::Workshop, r->workshop_type);
        if (!bld)
        {
            reason << "allocInstance(Workshop) failed";
            return false;
        }
        if (!Buildings::setSize(bld, r->size()))
        {
            delete bld;
            reason << "setSize(Workshop) failed";
            return false;
        }
        std::vector<df::item *> item;
        item.push_back(mat);
        if (!Buildings::constructWithItems(bld, item))
        {
            delete bld;
            reason << "constructWithItems(Workshop) failed";
            return false;
        }
        break;
    }
    case room_type::furnace:
    {
        if (r->furnace_type == furnace_type::NONE)
        {
            reason << "furnace has no type";
            return false;
        }
        df::item *mat = find_build_material(ai, true);
        if (!mat)
        {
            reason << "no free boulder for furnace";
            return false;
        }
        bld = Buildings::allocInstance(r->min, building_type::Furnace, r->furnace_type);
        if (!bld)
        {
            reason << "allocInstance(Furnace) failed";
            return false;
        }
        if (!Buildings::setSize(bld, r->size()))
        {
            delete bld;
            reason << "setSize(Furnace) failed";
            return false;
        }
        std::vector<df::item *> item;
        item.push_back(mat);
        if (!Buildings::constructWithItems(bld, item))
        {
            delete bld;
            reason << "constructWithItems(Furnace) failed";
            return false;
        }
        break;
    }
    case room_type::tradedepot:
    {
        // Trade depots are fixed 5x5 and need no materials; the
        // in-game designation queues a plain Construct building
        // job. Neither exported construct helper accepts them
        // (see construct_tradedepot), so queue the job directly.
        bld = Buildings::allocInstance(r->min, building_type::TradeDepot);
        if (!bld)
        {
            reason << "allocInstance(TradeDepot) failed";
            return false;
        }
        if (!Buildings::setSize(bld, r->size()))
        {
            delete bld;
            reason << "setSize(TradeDepot) failed";
            return false;
        }
        if (!construct_tradedepot(bld))
        {
            delete bld;
            reason << "construct(TradeDepot) failed";
            return false;
        }
        break;
    }
    case room_type::farmplot:
    {
        bld = Buildings::allocInstance(r->min, building_type::FarmPlot);
        if (!bld)
        {
            reason << "allocInstance(FarmPlot) failed";
            return false;
        }
        if (!Buildings::setSize(bld, r->size()))
        {
            delete bld;
            reason << "setSize(FarmPlot) failed";
            return false;
        }
        if (!Buildings::constructWithItems(bld, std::vector<df::item *>()))
        {
            delete bld;
            reason << "constructWithItems(FarmPlot) failed";
            return false;
        }
        break;
    }
    default:
        // Corridors, bedrooms, dining halls, noblerooms, locations,
        // infirmaries, jails, releasecages, cisterns, ponds, pastures
        // and outposts have no primary building in this build; their
        // layout furniture (if any) is handled by furnish_room().
        // Returning true with bld == nullptr keeps progress_construction
        // from re-trying; construction_complete() stays false, so the
        // room is never marked finished until furniture is done.
        // Treat "no primary building needed" as queued-complete for
        // primary-building purposes by recording a sentinel-free
        // state: leave bld_id == -1 and let the caller skip.
        std::ostringstream type_name;
        type_name << r->type;  // df-ai enums have operator<<, not enum_traits
        reason << "no primary building for room type " << type_name.str();
        return false;
    }
    r->bld_id = bld->id;
    ai.debug(out, "queued construction for " + AI::describe_room(r) + " (bld " + std::to_string(bld->id) + ")");
    return true;
}

int32_t Plan::furnish_room(color_ostream & out, room *r)
{
    if (!r || r->status != room_status::dug)
    {
        return 0;
    }
    std::ostringstream discard;
    if (!r->constructions_done(discard))
    {
        return 0;
    }
    int32_t queued = 0;
    for (auto *f : r->layout)
    {
        if (f->type == layout_type::none || f->ignore)
        {
            continue;
        }
        if (f->bld_id >= 0)
        {
            // A recorded id is not proof the building exists: DF
            // removes queued buildings whose construction is
            // cancelled, and completed ones can vanish too (region40:
            // beds 16/18/20 and doors 17/19/21 were gone while the
            // plan kept their ids, so the rooms stayed dug forever).
            // Still under construction or complete: leave it alone.
            // Vanished: forget the id and fall through to re-queue.
            df::building *bld = df::building::find(f->bld_id);
            if (bld)
            {
                continue;
            }
            ai.debug(out, "furniture building vanished, re-queueing: " + AI::describe_furniture(f));
            if (r->bld_id == f->bld_id)
            {
                r->bld_id = -1;
            }
            f->bld_id = -1;
        }
        if (queued_furniture.count(f))
        {
            continue;
        }
        df::coord t = r->min + f->pos;
        auto *tt = Maps::getTileType(t);
        if (!tt || ENUM_ATTR(tiletype_shape, basic_shape, ENUM_ATTR(tiletype, shape, *tt)) == tiletype_shape_basic::Wall)
        {
            continue; // waiting for excavation
        }
        bool ok = false;
        switch (f->type)
        {
        case layout_type::bed:
            ok = queue_furniture(ai, out, r, f, building_type::Bed, -1, stock_item::bed);
            break;
        case layout_type::chair:
            ok = queue_furniture(ai, out, r, f, building_type::Chair, -1, stock_item::chair);
            break;
        case layout_type::table:
            ok = queue_furniture(ai, out, r, f, building_type::Table, -1, stock_item::table);
            break;
        case layout_type::door:
            ok = queue_furniture(ai, out, r, f, building_type::Door, -1, stock_item::door);
            break;
        case layout_type::cabinet:
            ok = queue_furniture(ai, out, r, f, building_type::Cabinet, -1, stock_item::cabinet);
            break;
        case layout_type::armor_stand:
            ok = queue_furniture(ai, out, r, f, building_type::Armorstand, -1, stock_item::armor_stand);
            break;
        case layout_type::cage:
            ok = queue_furniture(ai, out, r, f, building_type::Cage, -1, stock_item::cage);
            break;
        case layout_type::chest:
            ok = queue_furniture(ai, out, r, f, building_type::Box, -1, stock_item::chest);
            break;
        case layout_type::lever:
            ok = queue_furniture(ai, out, r, f, building_type::Trap, int32_t(trap_type::Lever), stock_item::mechanism);
            break;
        case layout_type::cage_trap:
            ok = queue_furniture(ai, out, r, f, building_type::Trap, int32_t(trap_type::CageTrap), stock_item::mechanism);
            break;
        case layout_type::gear_assembly:
            ok = queue_furniture(ai, out, r, f, building_type::GearAssembly, -1, stock_item::mechanism);
            break;
        case layout_type::archery_target:
            // Needs a free boulder; queue_furniture consumes one
            // `kind` item, so use stone here.
            ok = queue_furniture(ai, out, r, f, building_type::ArcheryTarget, -1, stock_item::stone);
            break;
        default:
            // bookcase, coffin, floodgate, hatch, hive, nest_box,
            // offering_place, pedestal, restraint, roller, statue,
            // track_stop, traction_bench, vertical_axle, weapon_rack,
            // well: excluded (unverified item mapping or
            // multi-item / special construction). Left unbuilt and
            // reported by furniture_complete() == false.
            continue;
        }
        if (ok)
        {
            queued_furniture.insert(f);
            queued++;
        }
    }
    return queued;
}
