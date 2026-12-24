#include "plan_priorities.h"
#include "ai.h"
#include "plan.h"

#include <functional>

#include "modules/Buildings.h"

#include "df/buildings_other_id.h"
#include "df/world.h"

REQUIRE_GLOBAL(world);

#undef ENUM_ITEM
#undef END_ENUM

#define AI_ENUM_PROPERTY(type, name) \
    if (name##_not.count(obj->name)) \
    { \
        return false; \
    } \
    if (!name.empty() && !name.count(obj->name)) \
    { \
        return false; \
    }
#define DF_ENUM_PROPERTY(type, name) \
    if (name##_not.count(obj->name)) \
    { \
        return false; \
    } \
    if (!name.empty() && !name.count(obj->name)) \
    { \
        return false; \
    }
#define AI_ENUM_SET_PROPERTY(type, name) \
    for (auto e : obj->name) \
    { \
        if (name##_not.count(e)) \
        { \
            return false; \
        } \
        if (!name.empty() && !name.count(e)) \
        { \
            return false; \
        } \
    }
#define DF_ENUM_SET_PROPERTY(type, name) \
    for (auto e : obj->name) \
    { \
        if (name##_not.count(e)) \
        { \
            return false; \
        } \
        if (!name.empty() && !name.count(e)) \
        { \
            return false; \
        } \
    }
#define STRING_PROPERTY(name) \
    if (name##_not.count(obj->name)) \
    { \
        return false; \
    } \
    if (!name.empty() && !name.count(obj->name)) \
    { \
        return false; \
    }
#define BOOL_PROPERTY(name, value) \
    if (!name.is_match(obj->value)) \
    { \
        return false; \
    }
#define BETWEEN_PROPERTY(type, name, value) \
    if (!name.is_match(obj->value)) \
    { \
        return false; \
    }
#define COUNT_PROPERTY(filter, name) \
    for (auto & f : name) \
    { \
        if (!f.is_match(obj->name)) \
        { \
            return false; \
        } \
    }
#define FILTER_PROPERTY(filter, name) \
{ \
    bool any_match = name.empty(); \
    for (auto & f : name) \
    { \
        if (f.is_match(obj->name)) \
        { \
            any_match = true; \
            break; \
        } \
    } \
    if (!any_match) \
    { \
        return false; \
    } \
    for (auto & f : name##_not) \
    { \
        if (f.is_match(obj->name)) \
        { \
            return false; \
        } \
    } \
}

bool plan_priority_t::room_filter_t::is_match(room * const & obj) const
{
    if (!obj)
    {
        return false;
    }

    ROOM_FILTER_PROPERTIES

    return true;
}

bool plan_priority_t::furniture_filter_t::is_match(furniture * const & obj) const
{
    if (!obj)
    {
        return false;
    }

    FURNITURE_FILTER_PROPERTIES

    return true;
}

#undef AI_ENUM_PROPERTY
#undef DF_ENUM_PROPERTY
#undef AI_ENUM_SET_PROPERTY
#undef DF_ENUM_SET_PROPERTY
#undef STRING_PROPERTY
#undef BOOL_PROPERTY
#undef BETWEEN_PROPERTY
#undef COUNT_PROPERTY
#undef FILTER_PROPERTY

#define STR2(x) #x
#define STR(x) STR2(x)


bool plan_priority_t::act(AI & ai, color_ostream & out, std::ostream & reason)
{
    checked = true;

    auto check_count = [this, &ai]() -> bool
    {
        for (auto & c : count)
        {
            if (!c.is_match(ai.plan.rooms_and_corridors))
            {
                return false;
            }
        }
        return true;
    };

    if (!check_count())
    {
        return false;
    }

    switch (action)
    {
        case plan_priority_action::dig:
        case plan_priority_action::dig_immediate:
        case plan_priority_action::unignore_furniture:
        case plan_priority_action::finish:
            for (room *r : ai.plan.rooms_and_corridors)
            {
                if ((action == plan_priority_action::dig || action == plan_priority_action::dig_immediate) && r->status >= room_status::dug)
                {
                    continue;
                }
                if (action == plan_priority_action::unignore_furniture)
                {
                    bool any_unbuilt_furniture = false;
                    for (auto f : r->layout)
                    {
                        if (f->type == layout_type::none)
                        {
                            continue;
                        }

                        if (f->bld_id == -1)
                        {
                            any_unbuilt_furniture = true;
                            break;
                        }

                        auto bld = df::building::find(f->bld_id);
                        if (!bld || bld->getBuildStage() != bld->getMaxBuildStage())
                        {
                            any_unbuilt_furniture = true;
                            break;
                        }
                    }

                    if (!any_unbuilt_furniture)
                    {
                        continue;
                    }
                }
                if (action == plan_priority_action::finish && r->furnished)
                {
                    continue;
                }

                bool any_match = false;
                for (auto & f : match_not)
                {
                    if (f.is_match(r))
                    {
                        any_match = true;
                    }
                }
                if (any_match)
                {
                    continue;
                }

                for (auto & f : match)
                {
                    if (f.is_match(r))
                    {
                        any_match = true;
                        break;
                    }
                }
                if (!any_match)
                {
                    continue;
                }

                working = true;

                switch (action)
                {
                    case plan_priority_action::dig:
                        if (do_dig(ai, out, r))
                        {
                            reason << "want dig: " << AI::describe_room(r);
                            if (!keep_going || !check_count())
                            {
                                return !keep_going;
                            }
                            reason << "; ";
                        }
                        break;
                    case plan_priority_action::dig_immediate:
                        if (do_dig_immediate(ai, out, r))
                        {
                            reason << "dig room: " << AI::describe_room(r);
                            if (!keep_going || !check_count())
                            {
                                return !keep_going;
                            }
                            reason << "; ";
                        }
                        break;
                    case plan_priority_action::unignore_furniture:
                        if (do_unignore_furniture(ai, out, r))
                        {
                            reason << "furnishing: " << AI::describe_room(r);
                            if (!keep_going || !check_count())
                            {
                                return !keep_going;
                            }
                            reason << "; ";
                        }
                        break;
                    case plan_priority_action::finish:
                        if (do_finish(ai, out, r))
                        {
                            reason << "finishing: " << AI::describe_room(r);
                            if (!keep_going || !check_count())
                            {
                                return !keep_going;
                            }
                            reason << "; ";
                        }
                        break;
                    case plan_priority_action::start_ore_search:
                    case plan_priority_action::past_initial_phase:
                    case plan_priority_action::deconstruct_wagons:
                    case plan_priority_action::dig_next_cavern_outpost:
                    case plan_priority_action::_plan_priority_action_count:
                        break;
                }
            }
            break;
        case plan_priority_action::start_ore_search:
            if (do_start_ore_search(ai, out))
            {
                working = true;
                reason << "starting search for ore; ";
                return !keep_going;
            }
            break;
        case plan_priority_action::past_initial_phase:
            if (do_past_initial_phase(ai, out))
            {
                working = true;
                reason << "past initial phase; ";
                return !keep_going;
            }
            break;
        case plan_priority_action::deconstruct_wagons:
            if (do_deconstruct_wagons(ai, out))
            {
                working = true;
                reason << "deconstructing wagons; ";
                return !keep_going;
            }
            break;
        case plan_priority_action::dig_next_cavern_outpost:
            if (do_dig_next_cavern_outpost(ai, out))
            {
                working = true;
                reason << "digging next cavern outpost; ";
                return !keep_going;
            }
            break;
        case plan_priority_action::_plan_priority_action_count:
            break;
    }
    return false;
}

bool plan_priority_t::do_dig(AI & ai, color_ostream & out, room *r)
{
    return ai.plan.wantdig(out, r, r->outdoor ? 1 : 0);
}

bool plan_priority_t::do_dig_immediate(AI & ai, color_ostream & out, room *r)
{
    return ai.plan.digroom(out, r, true);
}

bool plan_priority_t::do_unignore_furniture(AI & ai, color_ostream & out, room *r)
{
    bool any = false;
    for (furniture *f : r->layout)
    {
        if (f->ignore)
        {
            any = true;
            f->ignore = false;
        }
    }

    if (any && (r->status == room_status::dug || r->status == room_status::finished))
    {
        ai.plan.furnish_room(out, r);
    }

    return any;
}

bool plan_priority_t::do_finish(AI & ai, color_ostream & out, room *r)
{
    if (r->status != room_status::finished)
    {
        return false;
    }

    if (r->furnished)
    {
        return false;
    }

    r->furnished = true;

    for (furniture *f : r->layout)
    {
        f->ignore = false;
    }

    ai.plan.furnish_room(out, r);
    ai.plan.smooth_room(out, r);

    return true;
}

bool plan_priority_t::do_start_ore_search(AI & ai, color_ostream &)
{
    if (ai.plan.should_search_for_metal)
    {
        return false;
    }
    ai.plan.should_search_for_metal = true;
    return true;
}

bool plan_priority_t::do_past_initial_phase(AI & ai, color_ostream &)
{
    if (ai.plan.past_initial_phase)
    {
        return false;
    }
    ai.plan.past_initial_phase = true;
    return true;
}

bool plan_priority_t::do_deconstruct_wagons(AI & ai, color_ostream &)
{
    if (ai.plan.deconstructed_wagons)
    {
        return false;
    }
    for (auto wagon : world->buildings.other[buildings_other_id::WAGON])
    {
        Buildings::deconstruct(wagon);
    }
    ai.plan.deconstructed_wagons = true;
    return true;
}

bool plan_priority_t::do_dig_next_cavern_outpost(AI & ai, color_ostream & out)
{
   bool any_outpost = false;
   for (auto & t : ai.plan.tasks_generic)
   {
       if (t->type != task_type::want_dig && t->type != task_type::dig_room && t->type != task_type::dig_room_immediate)
       {
           continue;
       }
       if (t->r->type == room_type::outpost || (t->r->type == room_type::corridor && t->r->corridor_type == corridor_type::outpost))
       {
           any_outpost = true;
           break;
       }
   }
   if (!any_outpost && ai.plan.setup_blueprint_caverns(out) == CR_OK)
   {
       ai.debug(out, "found next cavern");
       ai.plan.categorize_all();
       return true;
   }
   return false;
}

static bool is_room_task(task *t)
{
    return t->type == task_type::check_construct ||
        t->type == task_type::check_furnish ||
        t->type == task_type::construct_activityzone ||
        t->type == task_type::construct_farmplot ||
        t->type == task_type::construct_furnace ||
        t->type == task_type::construct_stockpile ||
        t->type == task_type::construct_tradedepot ||
        t->type == task_type::construct_windmill ||
        t->type == task_type::construct_workshop ||
        t->type == task_type::furnish ||
        t->type == task_type::monitor_farm_irrigation ||
        t->type == task_type::monitor_room_value ||
        t->type == task_type::setup_farmplot;
}

bool plan_priority_t::match_task(task *t) const
{
    switch (action)
    {
        case plan_priority_action::dig:
            if (t->type != task_type::want_dig && t->type != task_type::dig_room && !is_room_task(t))
            {
                return false;
            }

            break;
        case plan_priority_action::dig_immediate:
            if (t->type != task_type::dig_room_immediate && !is_room_task(t))
            {
                return false;
            }

            break;
        case plan_priority_action::unignore_furniture:
            if (t->type != task_type::furnish && t->type != task_type::check_furnish)
            {
                return false;
            }

            break;
        case plan_priority_action::finish:
            return false; // TODO
        default:
            return false;
    }

    for (auto & f : match_not)
    {
        if (f.is_match(t->r))
        {
            return false;
        }
    }

    for (auto & f : match)
    {
        if (f.is_match(t->r))
        {
            return true;
        }
    }

    return false;
}
