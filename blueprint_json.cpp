// JSON persistence support shared by blueprint validation and the full AI.
// Extracted verbatim from plan_priorities.cpp, stocks.cpp and room.cpp so
// `ai validate` links without the AI engine, hooks or Boost.
#include "plan_priorities.h"
#include "watch.h"

#define STR2(x) #x
#define STR(x) STR2(x)

#define BEGIN_ENUM BEGIN_IMPLEMENT_ENUM
#define ENUM_ITEM IMPLEMENT_ENUM_ITEM
#define END_ENUM END_IMPLEMENT_ENUM
PLAN_PRIORITY_ENUMS
#undef BEGIN_ENUM

#define BEGIN_ENUM BEGIN_IMPLEMENT_ENUM
#define ENUM_ITEM IMPLEMENT_ENUM_ITEM
#define END_ENUM END_IMPLEMENT_ENUM
STOCKS_ENUMS
#undef BEGIN_ENUM

#define BEGIN_ENUM BEGIN_IMPLEMENT_ENUM
#define ENUM_ITEM IMPLEMENT_ENUM_ITEM
#define END_ENUM END_IMPLEMENT_ENUM
ROOM_ENUMS
#undef BEGIN_ENUM
#undef ENUM_ITEM
#undef END_ENUM

#define AI_ENUM_PROPERTY(type, name) \
    if (!obj.isMember(STR(name))) \
    { \
        name.clear(); \
    } \
    else if (obj[STR(name)].isArray()) \
    { \
        if (!apply_enum_set(name, obj, STR(name), error)) \
        { \
            return false; \
        } \
    } \
    else \
    { \
        type e; \
        if (!apply_enum(e, obj, STR(name), error)) \
        { \
            return false; \
        } \
        name.clear(); \
        name.insert(e); \
    } \
    if (!obj.isMember(STR(name) "_not")) \
    { \
        name##_not.clear(); \
    } \
    else if (obj[STR(name) "_not"].isArray()) \
    { \
        if (!apply_enum_set(name##_not, obj, STR(name) "_not", error)) \
        { \
            return false; \
        } \
    } \
    else \
    { \
        type e; \
        if (!apply_enum(e, obj, STR(name) "_not", error)) \
        { \
            return false; \
        } \
        name##_not.clear(); \
        name##_not.insert(e); \
    }
#define DF_ENUM_PROPERTY(type, name) \
    if (!obj.isMember(STR(name))) \
    { \
        name.clear(); \
    } \
    else if (obj[STR(name)].isArray()) \
    { \
        if (!apply_enum_set(name, obj, STR(name), error)) \
        { \
            return false; \
        } \
    } \
    else \
    { \
        type e; \
        if (!apply_enum(e, obj, STR(name), error)) \
        { \
            return false; \
        } \
        name.clear(); \
        name.insert(e); \
    } \
    if (!obj.isMember(STR(name) "_not")) \
    { \
        name##_not.clear(); \
    } \
    else if (obj[STR(name) "_not"].isArray()) \
    { \
        if (!apply_enum_set(name##_not, obj, STR(name) "_not", error)) \
        { \
            return false; \
        } \
    } \
    else \
    { \
        type e; \
        if (!apply_enum(e, obj, STR(name) "_not", error)) \
        { \
            return false; \
        } \
        name##_not.clear(); \
        name##_not.insert(e); \
    }
#define AI_ENUM_SET_PROPERTY(type, name) \
    if (!obj.isMember(STR(name))) \
    { \
        name.clear(); \
    } \
    else if (obj[STR(name)].isArray()) \
    { \
        if (!apply_enum_set(name, obj, STR(name), error)) \
        { \
            return false; \
        } \
    } \
    else \
    { \
        type e; \
        if (!apply_enum(e, obj, STR(name), error)) \
        { \
            return false; \
        } \
        name.clear(); \
        name.insert(e); \
    } \
    if (!obj.isMember(STR(name) "_not")) \
    { \
        name##_not.clear(); \
    } \
    else if (obj[STR(name) "_not"].isArray()) \
    { \
        if (!apply_enum_set(name##_not, obj, STR(name) "_not", error)) \
        { \
            return false; \
        } \
    } \
    else \
    { \
        type e; \
        if (!apply_enum(e, obj, STR(name) "_not", error)) \
        { \
            return false; \
        } \
        name##_not.clear(); \
        name##_not.insert(e); \
    }
#define DF_ENUM_SET_PROPERTY(type, name) \
    if (!obj.isMember(STR(name))) \
    { \
        name.clear(); \
    } \
    else if (obj[STR(name)].isArray()) \
    { \
        if (!apply_enum_set(name, obj, STR(name), error)) \
        { \
            return false; \
        } \
    } \
    else \
    { \
        type e; \
        if (!apply_enum(e, obj, STR(name), error)) \
        { \
            return false; \
        } \
        name.clear(); \
        name.insert(e); \
    } \
    if (!obj.isMember(STR(name) "_not")) \
    { \
        name##_not.clear(); \
    } \
    else if (obj[STR(name) "_not"].isArray()) \
    { \
        if (!apply_enum_set(name##_not, obj, STR(name) "_not", error)) \
        { \
            return false; \
        } \
    } \
    else \
    { \
        type e; \
        if (!apply_enum(e, obj, STR(name) "_not", error)) \
        { \
            return false; \
        } \
        name##_not.clear(); \
        name##_not.insert(e); \
    }
#define STRING_PROPERTY(name) \
    if (!obj.isMember(STR(name))) \
    { \
        name.clear(); \
    } \
    else \
    { \
        Json::Value val = obj[STR(name)]; \
        obj.removeMember(STR(name)); \
        if (val.isArray() && std::find_if(val.begin(), val.end(), [](Json::Value & v) -> bool { return !v.isString(); }) == val.end()) \
        { \
            name.clear(); \
            for (auto & v : val) \
            { \
                if (!name.insert(v.asString()).second) \
                { \
                    error = STR(name) " contains duplicate value " + v.asString(); \
                    return false; \
                } \
            } \
        } \
        else if (val.isString()) \
        { \
            name.clear(); \
            name.insert(val.asString()); \
        } \
        else \
        { \
            error = STR(name) " must be a string or an array of strings"; \
            return false; \
        } \
    } \
    if (!obj.isMember(STR(name) "_not")) \
    { \
        name##_not.clear(); \
    } \
    else \
    { \
        Json::Value val = obj[STR(name) "_not"]; \
        obj.removeMember(STR(name) "_not"); \
        if (val.isArray() && std::find_if(val.begin(), val.end(), [](Json::Value & v) -> bool { return !v.isString(); }) == val.end()) \
        { \
            name##_not.clear(); \
            for (auto & v : val) \
            { \
                if (!name##_not.insert(v.asString()).second) \
                { \
                    error = STR(name) "_not contains duplicate value " + v.asString(); \
                    return false; \
                } \
            } \
        } \
        else if (val.isString()) \
        { \
            name##_not.clear(); \
            name##_not.insert(val.asString()); \
        } \
        else \
        { \
            error = STR(name) "_not must be a string or an array of strings"; \
            return false; \
        } \
    }
#define BOOL_PROPERTY(name, value) \
    if (!obj.isMember(STR(name))) \
    { \
        name.has_value = false; \
    } \
    else \
    { \
        Json::Value val = obj[STR(name)]; \
        obj.removeMember(STR(name)); \
        if (!name.apply(val, error)) \
        { \
            return false; \
        } \
    }
#define BETWEEN_PROPERTY(type, name, value) \
    if (!obj.isMember(STR(name))) \
    { \
        name.has_min = false; \
        name.has_max = false; \
    } \
    else \
    { \
        Json::Value val = obj[STR(name)]; \
        obj.removeMember(STR(name)); \
        if (!name.apply(val, error)) \
        { \
            return false; \
        } \
    }
#define COUNT_PROPERTY(filter, name) \
    if (!apply_optional_vector(name, obj, STR(name), error)) \
    { \
        return false; \
    }
#define FILTER_PROPERTY(filter, name) \
    if (!apply_optional_vector(name, obj, STR(name), error) || !apply_optional_vector(name##_not, obj, STR(name) "_not", error)) \
    { \
        return false; \
    }


bool plan_priority_t::apply(Json::Value & obj, std::string & error)
{
    keep_going = false;
    if (obj.isMember("continue") && !apply_bool(keep_going, obj, "continue", error))
    {
        return false;
    }

    checked = false;
    working = false;

    name.clear();
    if (obj.isMember("name"))
    {
        name = obj["name"].asString();
        obj.removeMember("name");
    }

    if (!obj.isMember("action"))
    {
        error = "missing required property: \"action\"";
        return false;
    }
    if (!apply_enum(action, obj, "action", error))
    {
        return false;
    }

    FILTER_PROPERTY(room_filter_t, match)
    COUNT_PROPERTY(room_filter_t, count)

    return apply_unhandled_properties(obj, "priority", error);
}

bool plan_priority_t::room_filter_t::apply(Json::Value & obj, std::string & error)
{
    ROOM_FILTER_PROPERTIES

    return apply_unhandled_properties(obj, "room filter", error);
}

bool plan_priority_t::furniture_filter_t::apply(Json::Value & obj, std::string & error)
{
    FURNITURE_FILTER_PROPERTIES

    return apply_unhandled_properties(obj, "layout filter", error);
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

template<typename elem_t, typename vec_t = std::set<elem_t>>
static void optional_vector_to_json(Json::Value & obj, const std::string & name, const vec_t & vec, std::function<Json::Value(const elem_t &)> convert)
{
    if (vec.empty())
    {
        return;
    }
    if (vec.size() == 1)
    {
        obj[name] = convert(*vec.begin());
        return;
    }
    Json::Value arr(Json::arrayValue);
    for (auto & e : vec)
    {
        arr.append(convert(e));
    }
}

#define AI_ENUM_PROPERTY(type, name) \
    optional_vector_to_json<type>(obj, STR(name), name, [](const type e) -> Json::Value { std::ostringstream str; str << e; return str.str(); }); \
    optional_vector_to_json<type>(obj, STR(name) "_not", name##_not, [](const type e) -> Json::Value { std::ostringstream str; str << e; return str.str(); });
#define DF_ENUM_PROPERTY(type, name) \
    optional_vector_to_json<type>(obj, STR(name), name, [](const type e) -> Json::Value { return enum_item_key(e); }); \
    optional_vector_to_json<type>(obj, STR(name) "_not", name##_not, [](const type e) -> Json::Value { return enum_item_key(e); });
#define AI_ENUM_SET_PROPERTY(type, name) \
    optional_vector_to_json<type>(obj, STR(name), name, [](const type e) -> Json::Value { std::ostringstream str; str << e; return str.str(); }); \
    optional_vector_to_json<type>(obj, STR(name) "_not", name##_not, [](const type e) -> Json::Value { std::ostringstream str; str << e; return str.str(); });
#define DF_ENUM_SET_PROPERTY(type, name) \
    optional_vector_to_json<type>(obj, STR(name), name, [](const type e) -> Json::Value { return enum_item_key(e); }); \
    optional_vector_to_json<type>(obj, STR(name) "_not", name##_not, [](const type e) -> Json::Value { return enum_item_key(e); });
#define STRING_PROPERTY(name) \
    optional_vector_to_json<std::string>(obj, STR(name), name, [](const std::string & s) -> Json::Value { return s; }); \
    optional_vector_to_json<std::string>(obj, STR(name) "_not", name##_not, [](const std::string & s) -> Json::Value { return s; });
#define BOOL_PROPERTY(name, value) \
    if (name.has_value) \
    { \
        obj[STR(name)] = name.to_json(); \
    }
#define BETWEEN_PROPERTY(type, name, value) \
    if (name.has_min || name.has_max) \
    { \
        obj[STR(name)] = name.to_json(); \
    }
#define COUNT_PROPERTY(filter, name) \
    optional_vector_to_json<count_t<filter>, std::vector<count_t<filter>>>(obj, STR(name), name, [](const count_t<filter> & c) -> Json::Value { return c.to_json(); });
#define FILTER_PROPERTY(filter, name) \
    optional_vector_to_json<filter, std::vector<filter>>(obj, STR(name), name, [](const filter & f) -> Json::Value { return f.to_json(); }); \
    optional_vector_to_json<filter, std::vector<filter>>(obj, STR(name) "_not", name##_not, [](const filter & f) -> Json::Value { return f.to_json(); });

Json::Value plan_priority_t::to_json() const
{
    Json::Value obj(Json::objectValue);

    if (keep_going)
    {
        obj["continue"] = true;
    }

    if (name.size())
    {
        obj["name"] = name;
    }

    std::ostringstream str;
    str << action;
    obj["action"] = str.str();

    FILTER_PROPERTY(room_filter_t, match)
    COUNT_PROPERTY(room_filter_t, count)

    return obj;
}

Json::Value plan_priority_t::room_filter_t::to_json() const
{
    Json::Value obj(Json::objectValue);

    ROOM_FILTER_PROPERTIES

    return obj;
}

Json::Value plan_priority_t::furniture_filter_t::to_json() const
{
    Json::Value obj(Json::objectValue);

    FURNITURE_FILTER_PROPERTIES

    return obj;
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

Json::Value priorities_to_json(const std::vector<plan_priority_t> & vec)
{
    Json::Value arr(Json::arrayValue);
    for (auto & p : vec)
    {
        arr.append(p.to_json());
    }
    return arr;
}

bool priorities_from_json(std::vector<plan_priority_t> & vec, Json::Value & arr, std::string & error)
{
    if (!arr.isArray())
    {
        error = "priorities must be an array";
        return false;
    }

    vec.clear();
    vec.resize(size_t(arr.size()));
    for (Json::ArrayIndex i = 0; i < arr.size(); i++)
    {
        if (!vec.at(size_t(i)).apply(arr[i], error))
        {
            error += stl_sprintf(" (at priorities index %d)", i);
            return false;
        }
    }
    return true;
}

struct Watch Watch;

void Watch::reset()
{
    Needed.clear();
    NeededPerDwarf.clear();
    WatchStock.clear();
    AlsoCount.clear();

    Needed[stock_item::ammo_combat] = 50;
    Needed[stock_item::ammo_training] = 50;
    Needed[stock_item::anvil] = 1;
    Needed[stock_item::armor_feet] = 4;
    Needed[stock_item::armor_hands] = 4;
    Needed[stock_item::armor_head] = 2;
    Needed[stock_item::armor_legs] = 2;
    Needed[stock_item::armor_shield] = 2;
    Needed[stock_item::armor_stand] = 1;
    Needed[stock_item::armor_torso] = 2;
    Needed[stock_item::ash] = 1;
    Needed[stock_item::axe] = 2;
    Needed[stock_item::backpack] = 2;
    Needed[stock_item::bag] = 3;
    Needed[stock_item::barrel] = 4;
    Needed[stock_item::bed] = 4;
    Needed[stock_item::bin] = 4;
    Needed[stock_item::block] = 6;
    Needed[stock_item::bone] = 2;
    Needed[stock_item::book_binding] = 1;
    Needed[stock_item::bookcase] = 2;
    Needed[stock_item::bucket] = 2;
    Needed[stock_item::cabinet] = 4;
    Needed[stock_item::cage] = 3;
    Needed[stock_item::cage_metal] = 1;
    Needed[stock_item::chair] = 3;
    Needed[stock_item::chest] = 4;
    Needed[stock_item::clothes_feet] = 4;
    Needed[stock_item::clothes_hands] = 4;
    Needed[stock_item::clothes_head] = 2;
    Needed[stock_item::clothes_legs] = 2;
    Needed[stock_item::clothes_torso] = 2;
    Needed[stock_item::coal] = 12;
    Needed[stock_item::coffin] = 2;
    Needed[stock_item::crafts] = 50;
    Needed[stock_item::crutch] = 1;
    Needed[stock_item::die] = 3;
    Needed[stock_item::door] = 4;
    Needed[stock_item::drink] = 50;
    Needed[stock_item::dye] = 10;
    Needed[stock_item::dye_seeds] = 10;
    Needed[stock_item::flask] = 2;
    Needed[stock_item::floodgate] = 1;
    Needed[stock_item::food_storage] = 4;
    Needed[stock_item::goblet] = 10;
    Needed[stock_item::gypsum] = 1;
    Needed[stock_item::hatch_cover] = 2;
    Needed[stock_item::hive] = 1;
    Needed[stock_item::jug] = 1;
    Needed[stock_item::lye] = 1;
    Needed[stock_item::meal] = 20;
    Needed[stock_item::mechanism] = 4;
    Needed[stock_item::minecart] = 1;
    Needed[stock_item::nest_box] = 1;
    Needed[stock_item::offering_place] = 1;
    Needed[stock_item::paper] = 5;
    Needed[stock_item::pedestal] = 1;
    Needed[stock_item::pick] = 2;
    Needed[stock_item::pipe_section] = 1;
    Needed[stock_item::plaster_powder] = 1;
    Needed[stock_item::potash] = 5;
    Needed[stock_item::quern] = 3;
    Needed[stock_item::quire] = 5;
    Needed[stock_item::quiver] = 2;
    Needed[stock_item::raw_coke] = 1;
    Needed[stock_item::rope] = 1;
    Needed[stock_item::screw] = 1;
    Needed[stock_item::slab] = 1;
    Needed[stock_item::slurry] = 5;
    Needed[stock_item::soap] = 1;
    Needed[stock_item::splint] = 1;
    Needed[stock_item::stepladder] = 2;
    Needed[stock_item::table] = 3;
    Needed[stock_item::thread_seeds] = 10;
    Needed[stock_item::toy] = 2;
    Needed[stock_item::traction_bench] = 1;
    Needed[stock_item::weapon_melee] = 2;
    Needed[stock_item::weapon_rack] = 1;
    Needed[stock_item::weapon_ranged] = 2;
    Needed[stock_item::wheelbarrow] = 1;
    Needed[stock_item::wood] = 16;

    NeededPerDwarf[stock_item::ammo_combat] = 250;
    NeededPerDwarf[stock_item::ammo_training] = 250;
    NeededPerDwarf[stock_item::armor_feet] = 6;
    NeededPerDwarf[stock_item::armor_hands] = 6;
    NeededPerDwarf[stock_item::armor_head] = 3;
    NeededPerDwarf[stock_item::armor_legs] = 3;
    NeededPerDwarf[stock_item::armor_shield] = 3;
    NeededPerDwarf[stock_item::armor_torso] = 3;
    NeededPerDwarf[stock_item::cloth] = 20;
    NeededPerDwarf[stock_item::clothes_feet] = 40;
    NeededPerDwarf[stock_item::clothes_hands] = 40;
    NeededPerDwarf[stock_item::clothes_head] = 20;
    NeededPerDwarf[stock_item::clothes_legs] = 20;
    NeededPerDwarf[stock_item::clothes_torso] = 20;
    NeededPerDwarf[stock_item::crafts] = 50;
    NeededPerDwarf[stock_item::drink] = 200;
    NeededPerDwarf[stock_item::meal] = 100;
    NeededPerDwarf[stock_item::potash] = 15;
    NeededPerDwarf[stock_item::slab] = 10;
    NeededPerDwarf[stock_item::soap] = 20;
    NeededPerDwarf[stock_item::toy] = 5;
    NeededPerDwarf[stock_item::weapon_melee] = 5;
    NeededPerDwarf[stock_item::weapon_ranged] = 5;

    WatchStock[stock_item::bag_plant] = 4;
    WatchStock[stock_item::bone] = 8;
    WatchStock[stock_item::clay] = 1;
    WatchStock[stock_item::cloth_nodye] = 10;
    WatchStock[stock_item::drink_fruit] = 5;
    WatchStock[stock_item::drink_plant] = 5;
    WatchStock[stock_item::food_ingredients] = 4;
    WatchStock[stock_item::goblinite] = 0;
    WatchStock[stock_item::honey] = 0;
    WatchStock[stock_item::honeycomb] = 0;
    WatchStock[stock_item::metal_ore] = 2;
    WatchStock[stock_item::metal_strand] = 0;
    WatchStock[stock_item::milk] = 0;
    WatchStock[stock_item::mill_plant] = 4;
    WatchStock[stock_item::raw_coke] = 2;
    WatchStock[stock_item::raw_fish] = 0;
    WatchStock[stock_item::rough_gem] = 6;
    WatchStock[stock_item::shell] = 1;
    WatchStock[stock_item::skull] = 0;
    WatchStock[stock_item::tallow] = 1;
    WatchStock[stock_item::thread_plant] = 10;
    WatchStock[stock_item::wool] = 0;
    WatchStock[stock_item::written_on_quire] = 0;

    AlsoCount.insert(stock_item::cloth);
    AlsoCount.insert(stock_item::dye_plant);
    AlsoCount.insert(stock_item::leather);
    AlsoCount.insert(stock_item::slurry_plant);
    AlsoCount.insert(stock_item::statue);
    AlsoCount.insert(stock_item::stone);
    AlsoCount.insert(stock_item::thread);
}

Json::Value Watch::to_json()
{
    Json::Value map(Json::objectValue);
    for (auto & needed : Needed)
    {
        std::ostringstream str;
        str << needed.first;
        map[str.str()] = Json::Value(Json::objectValue);
        map[str.str()]["needed"] = needed.second;
        if (NeededPerDwarf.count(needed.first))
        {
            map[str.str()]["per_cent"] = NeededPerDwarf.at(needed.first);
        }
        if (WatchStock.count(needed.first))
        {
            map[str.str()]["maximum"] = WatchStock.at(needed.first);
        }
    }
    for (auto & watch : WatchStock)
    {
        if (Needed.count(watch.first))
        {
            continue;
        }
        std::ostringstream str;
        str << watch.first;
        map[str.str()] = Json::Value(Json::objectValue);
        map[str.str()]["maximum"] = watch.second;
    }
    for (auto track : AlsoCount)
    {
        std::ostringstream str;
        str << track;
        map[str.str()] = Json::Value(Json::objectValue);
        map[str.str()]["track_only"] = true;
    }
    return map;
}

bool Watch::from_json(Json::Value & map, std::string & error)
{
    if (!map.isObject())
    {
        error = "stock_goals must be an object";
        return false;
    }

    reset();

    std::map<std::string, stock_item::item> item_names;
    for (auto item = stock_item::item(0); item < stock_item::_stock_item_count; item = stock_item::item(item + 1))
    {
        std::ostringstream str;
        str << item;
        item_names[str.str()] = item;
    }

    for (auto & member : map.getMemberNames())
    {
        if (!item_names.count(member))
        {
            error = "unexpected stock_goals item name '" + member + "'";
            return false;
        }

        auto item = item_names.at(member);

        Json::Value & v = map[member];
        size_t count = v.size();
        if (count == 1 && v.isMember("track_only") && v["track_only"].isBool() && v["track_only"].asBool())
        {
            Needed.erase(item);
            NeededPerDwarf.erase(item);
            WatchStock.erase(item);
            AlsoCount.insert(item);
            continue;
        }

        if (count == 3 && v.isMember("needed") && v["needed"].isIntegral() && v.isMember("per_cent") && v["per_cent"].isIntegral() && v.isMember("maximum") && v["maximum"].isIntegral())
        {
            Needed[item] = v["needed"].asInt();
            NeededPerDwarf[item] = v["per_cent"].asInt();
            WatchStock[item] = v["maximum"].asInt();
            AlsoCount.erase(item);
            continue;
        }

        if (count == 2 && v.isMember("needed") && v["needed"].isIntegral() && v.isMember("maximum") && v["maximum"].isIntegral())
        {
            Needed[item] = v["needed"].asInt();
            NeededPerDwarf.erase(item);
            WatchStock[item] = v["maximum"].asInt();
            AlsoCount.erase(item);
            continue;
        }

        if (count == 2 && v.isMember("needed") && v["needed"].isIntegral() && v.isMember("per_cent") && v["per_cent"].isIntegral())
        {
            Needed[item] = v["needed"].asInt();
            NeededPerDwarf[item] = v["per_cent"].asInt();
            WatchStock.erase(item);
            AlsoCount.erase(item);
            continue;
        }

        if (count == 1 && v.isMember("needed") && v["needed"].isIntegral())
        {
            Needed[item] = v["needed"].asInt();
            NeededPerDwarf.erase(item);
            WatchStock.erase(item);
            AlsoCount.erase(item);
            continue;
        }

        if (count == 1 && v.isMember("maximum") && v["maximum"].isIntegral())
        {
            Needed.erase(item);
            NeededPerDwarf.erase(item);
            WatchStock[item] = v["maximum"].asInt();
            AlsoCount.erase(item);
            continue;
        }

        error = "unexpected format for stock_goals item '" + member + "'";
        return false;
    }

    return true;
}
