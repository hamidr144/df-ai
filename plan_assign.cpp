#include "ai.h"
#include "plan.h"

#include "df/building.h"
#include "df/global_objects.h"
#include "df/unit.h"
#include "df/world.h"

REQUIRE_GLOBAL(world);

// assignment without viewscreen replay.
// * Beds: each completed bed building in a dug room reserves one
//   citizen (furniture::users). Citizens are taken from
//   ai.pop.citizen in ascending id order; a bed keeps its user
//   while the building stays complete, and releases it when the
//   building is gone/incomplete.
// * Workshops/farmplots: completed primary buildings record up to
//   two citizens as room::users (the dwarves who will work them).
//   This is bookkeeping only; the actual job assignment is done by
//   the game from labours enabled in Population::update() and the
//   manager orders queued in Stocks::update().
// No labour changes, nobles, squads or synthetic input here.

namespace
{
bool building_complete(df::building *bld)
{
    return bld && bld->getBuildStage() == bld->getMaxBuildStage();
}
} // namespace

void Plan::assign(color_ostream & out)
{
    if (!world || !single_room_done)
    {
        return;
    }
    // Deterministic citizen order: ai.pop.citizen is a std::set.
    std::vector<int32_t> citizens(ai.pop.citizen.begin(), ai.pop.citizen.end());
    size_t next_citizen = 0;
    auto take_citizen = [&]() -> int32_t
    {
        if (next_citizen >= citizens.size())
        {
            return -1;
        }
        return citizens[next_citizen++];
    };

    for (room *r : rooms_and_corridors)
    {
        if (r->status != room_status::dug && r->status != room_status::finished)
        {
            continue;
        }
        // Beds: reserve one citizen per completed bed.
        for (auto *f : r->layout)
        {
            if (f->type != layout_type::bed || f->ignore)
            {
                continue;
            }
            df::building *bld = f->bld_id >= 0 ? df::building::find(f->bld_id) : nullptr;
            if (!building_complete(bld))
            {
                f->users.clear();
                f->has_users = 0;
                continue;
            }
            if (f->users.empty())
            {
                int32_t id = take_citizen();
                if (id >= 0)
                {
                    f->users.insert(id);
                    f->has_users = 1;
                }
            }
        }
        // Workshops and farmplots: record up to two worker slots.
        if ((r->type == room_type::workshop || r->type == room_type::farmplot) && construction_complete(r))
        {
            if (r->users.size() < 2)
            {
                while (r->users.size() < 2)
                {
                    int32_t id = take_citizen();
                    if (id < 0)
                    {
                        break;
                    }
                    r->users.insert(id);
                }
                r->has_users = r->users.size();
            }
        }
    }
    (void)out;
}
