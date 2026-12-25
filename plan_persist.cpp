#include "ai.h"
#include "plan.h"
#include "stocks.h"

#include <cerrno>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

#include "modules/World.h"

#include "df/global_objects.h"
#include "df/world.h"

REQUIRE_GLOBAL(world);

// Persist format version. Bump when save() gains or drops fields in a
// way load() cannot tolerate; older files are rejected on resume.
static constexpr int32_t kPersistVersion = 1;

std::string Plan::persist_path()
{
    if (!world)
    {
        return std::string();
    }
    const std::string folder = World::ReadWorldFolder();
    if (folder.empty())
    {
        return std::string();
    }
    return "data/save/" + folder + "/df-ai-plan.dat";
}

command_result Plan::persist(color_ostream & out)
{
    if (rooms_and_corridors.empty())
    {
        // we haven't initialized yet.
        return CR_OK;
    }
    const std::string path = persist_path();
    if (path.empty())
    {
        ai.debug(out, "persist skipped: no current save folder");
        return CR_FAILURE;
    }
    // The save folder does not exist until the game makes its first
    // save; create it so persisting on disable does not depend on
    // the fort having been saved yet.
    {
        std::error_code ec;
        std::filesystem::create_directories(
            std::filesystem::path(path).parent_path(), ec);
    }
    // Serialize fully before opening the file: save() can throw
    // (e.g. a room not in the index), and truncating first would
    // destroy the previous good file and brick the next resume.
    std::string data;
    try
    {
        std::ostringstream buffer;
        save(buffer);
        data = buffer.str();
    }
    catch (const std::exception &)
    {
        ai.debug(out, "persist failed: could not serialize plan for " + path);
        return CR_FAILURE;
    }
    // Write to a temp file in the same directory, then rename:
    // a crash or disk-full mid-write must not destroy the previous
    // good file, and the rename only happens after a clean close.
    const std::string tmp_path = path + ".tmp";
    {
        std::ofstream f(tmp_path, std::ofstream::trunc);
        if (!f.good())
        {
            ai.debug(out, "persist failed: cannot open " + tmp_path);
            return CR_FAILURE;
        }
        f << data;
        f.close();
        if (f.fail())
        {
            ai.debug(out, "persist failed writing " + tmp_path);
            std::remove(tmp_path.c_str());
            return CR_FAILURE;
        }
    }
    std::error_code ec;
    std::filesystem::rename(tmp_path, path, ec);
    if (ec)
    {
        ai.debug(out, "persist failed: cannot replace " + path);
        std::remove(tmp_path.c_str());
        return CR_FAILURE;
    }
    return CR_OK;
}

command_result Plan::unpersist(color_ostream &)
{
    const std::string path = persist_path();
    if (path.empty())
    {
        return CR_FAILURE;
    }
    // Idempotent: removing a file that is not there is fine, but
    // a genuine removal failure must not be reported as success
    // (the blocking file would remain).
    if (std::remove(path.c_str()) == 0 || errno == ENOENT)
    {
        return CR_OK;
    }
    return CR_FAILURE;
}

bool Plan::resume(color_ostream & out, bool & file_present)
{
    file_present = false;
    const std::string path = persist_path();
    if (path.empty())
    {
        return false;
    }
    std::ifstream in(path);
    if (!in.good())
    {
        return false;
    }
    file_present = true;
    if (!load(in))
    {
        ai.debug(out, "resume rejected: " + path + " is missing fields, "
                       "has an incompatible format version, or belongs "
                       "to a different save");
        return false;
    }
    ai.debug(out, "resumed plan from " + path);
    return true;
}

void Plan::save(std::ostream & out)
{
    std::vector<furniture *> all_furniture;
    std::vector<room *> all_rooms;
    std::unordered_map<furniture *, size_t> furniture_index;
    std::unordered_map<room *, size_t> room_index;

    auto add_furniture = [&all_furniture, &furniture_index](furniture *f)
    {
        if (furniture_index.count(f))
            return;
        furniture_index[f] = all_furniture.size();
        all_furniture.push_back(f);
    };

    auto add_room = [add_furniture, &all_rooms, &room_index](room *r)
    {
        if (room_index.count(r))
            return;
        room_index[r] = all_rooms.size();
        all_rooms.push_back(r);

        for (auto it = r->layout.begin(); it != r->layout.end(); it++)
        {
            add_furniture(*it);
        }
    };

    for (auto it = rooms_and_corridors.begin(); it != rooms_and_corridors.end(); it++)
    {
        add_room(*it);
    }

    std::ostringstream stringify;

    Json::Value converted_rooms(Json::arrayValue);
    for (auto it = all_rooms.begin(); it != all_rooms.end(); it++)
    {
        Json::Value r(Json::objectValue);
        stringify.str(std::string());
        stringify.clear();
        stringify << (*it)->status;
        r["status"] = stringify.str();
        stringify.str(std::string());
        stringify.clear();
        stringify << (*it)->type;
        r["type"] = stringify.str();
        if ((*it)->type == room_type::corridor || (*it)->corridor_type != corridor_type::type())
        {
            stringify.str(std::string());
            stringify.clear();
            stringify << (*it)->corridor_type;
            r["corridor_type"] = stringify.str();
        }
        if ((*it)->type == room_type::farmplot || (*it)->farm_type != farm_type::type())
        {
            stringify.str(std::string());
            stringify.clear();
            stringify << (*it)->farm_type;
            r["farm_type"] = stringify.str();
        }
        if ((*it)->type == room_type::stockpile || (*it)->stockpile_type != stockpile_type::type())
        {
            stringify.str(std::string());
            stringify.clear();
            stringify << (*it)->stockpile_type;
            r["stockpile_type"] = stringify.str();
        }
        if ((*it)->type == room_type::nobleroom || (*it)->nobleroom_type != nobleroom_type::type())
        {
            stringify.str(std::string());
            stringify.clear();
            stringify << (*it)->nobleroom_type;
            r["nobleroom_type"] = stringify.str();
        }
        if ((*it)->type == room_type::outpost || (*it)->outpost_type != outpost_type::type())
        {
            stringify.str(std::string());
            stringify.clear();
            stringify << (*it)->outpost_type;
            r["outpost_type"] = stringify.str();
        }
        if ((*it)->type == room_type::location || (*it)->location_type != location_type::type())
        {
            stringify.str(std::string());
            stringify.clear();
            stringify << (*it)->location_type;
            r["location_type"] = stringify.str();
        }
        if ((*it)->type == room_type::cistern || (*it)->cistern_type != cistern_type::type())
        {
            stringify.str(std::string());
            stringify.clear();
            stringify << (*it)->cistern_type;
            r["cistern_type"] = stringify.str();
        }
        if ((*it)->type == room_type::workshop || (*it)->workshop_type != df::workshop_type())
        {
            r["workshop_type"] = enum_item_key((*it)->workshop_type);
        }
        if ((*it)->type == room_type::furnace || (*it)->furnace_type != df::furnace_type())
        {
            r["furnace_type"] = enum_item_key((*it)->furnace_type);
        }
        if (((*it)->type == room_type::workshop && (*it)->workshop_type == workshop_type::Custom) ||
            ((*it)->type == room_type::furnace && (*it)->furnace_type == furnace_type::Custom) ||
            !(*it)->raw_type.empty())
        {
            r["raw_type"] = (*it)->raw_type;
        }
        r["comment"] = (*it)->comment;
        Json::Value r_min(Json::arrayValue);
        r_min.append(Json::Int((*it)->min.x));
        r_min.append(Json::Int((*it)->min.y));
        r_min.append(Json::Int((*it)->min.z));
        r["min"] = r_min;
        Json::Value r_max(Json::arrayValue);
        r_max.append(Json::Int((*it)->max.x));
        r_max.append(Json::Int((*it)->max.y));
        r_max.append(Json::Int((*it)->max.z));
        r["max"] = r_max;
        Json::Value r_accesspath(Json::arrayValue);
        for (auto it_ = (*it)->accesspath.begin(); it_ != (*it)->accesspath.end(); it_++)
        {
            r_accesspath.append(Json::Int(room_index.at(*it_)));
        }
        r["accesspath"] = r_accesspath;
        Json::Value r_layout(Json::arrayValue);
        for (auto it_ = (*it)->layout.begin(); it_ != (*it)->layout.end(); it_++)
        {
            r_layout.append(Json::Int(furniture_index.at(*it_)));
        }
        r["layout"] = r_layout;
        r["owner"] = Json::Int((*it)->owner);
        r["bld_id"] = Json::Int((*it)->bld_id);
        r["squad_id"] = Json::Int((*it)->squad_id);
        r["level"] = Json::Int((*it)->level);
        r["noblesuite"] = Json::Int((*it)->noblesuite);
        r["queue"] = (*it)->queue;
        if ((*it)->workshop)
        {
            r["workshop"] = Json::Int(room_index.at((*it)->workshop));
        }
        Json::Value r_users(Json::arrayValue);
        for (auto it_ = (*it)->users.begin(); it_ != (*it)->users.end(); it_++)
        {
            r_users.append(Json::Int(*it_));
        }
        r["users"] = r_users;
        Json::Value r_channel_enable(Json::arrayValue);
        r_channel_enable.append(Json::Int((*it)->channel_enable.x));
        r_channel_enable.append(Json::Int((*it)->channel_enable.y));
        r_channel_enable.append(Json::Int((*it)->channel_enable.z));
        r["channel_enable"] = r_channel_enable;
        Json::Value r_stock_disable(Json::arrayValue);
        for (auto it_ = (*it)->stock_disable.begin(); it_ != (*it)->stock_disable.end(); it_++)
        {
            r_stock_disable.append(ENUM_KEY_STR(stockpile_list, *it_));
        }
        r["stock_disable"] = r_stock_disable;
        r["stock_specific1"] = (*it)->stock_specific1;
        r["stock_specific2"] = (*it)->stock_specific2;
        r["has_users"] = Json::LargestUInt((*it)->has_users);
        r["furnished"] = (*it)->furnished;
        r["queue_dig"] = (*it)->queue_dig;
        r["temporary"] = (*it)->temporary;
        r["outdoor"] = (*it)->outdoor;
        r["channeled"] = (*it)->channeled;
        if ((*it)->build_when_accessible)
        {
            r["build_when_accessible"] = true;
        }
        r["required_value"] = (*it)->required_value;
        if ((*it)->data1 != -1 || (*it)->data2 != -1)
        {
            r["data1"] = Json::Int((*it)->data1);
        }
        if ((*it)->data2 != -1)
        {
            r["data2"] = Json::Int((*it)->data2);
        }
        converted_rooms.append(r);
    }

    Json::Value converted_furniture(Json::arrayValue);
    for (auto it = all_furniture.begin(); it != all_furniture.end(); it++)
    {
        Json::Value f(Json::objectValue);
        stringify.str(std::string());
        stringify.clear();
        stringify << (*it)->type;
        f["type"] = stringify.str();
        f["construction"] = ENUM_KEY_STR(construction_type, (*it)->construction);
        f["dig"] = ENUM_KEY_STR(tile_dig_designation, (*it)->dig);
        f["bld_id"] = Json::Int((*it)->bld_id);
        f["x"] = Json::Int((*it)->pos.x);
        f["y"] = Json::Int((*it)->pos.y);
        f["z"] = Json::Int((*it)->pos.z);
        if ((*it)->target)
        {
            f["target"] = Json::Int(furniture_index.at((*it)->target));
        }
        Json::Value f_users(Json::arrayValue);
        for (auto it_ = (*it)->users.begin(); it_ != (*it)->users.end(); it_++)
        {
            f_users.append(Json::Int(*it_));
        }
        f["users"] = f_users;
        f["has_users"] = Json::LargestUInt((*it)->has_users);
        f["ignore"] = (*it)->ignore;
        f["makeroom"] = (*it)->makeroom;
        f["internal"] = (*it)->internal;
        f["comment"] = (*it)->comment;
        converted_furniture.append(f);
    }

    Json::Value all(Json::objectValue);
    all["v"] = Json::Int(kPersistVersion);
    if (world)
    {
        // Identity: the file lives inside this save's folder, and the
        // saved save_dir must match the world being loaded.
        all["save_dir"] = world->cur_savegame.save_dir;
    }
    all["r"] = converted_rooms;
    all["f"] = converted_furniture;
    all["entrance"] = Json::Int(room_index.at(fort_entrance));

    out << all;
}

bool Plan::load(std::istream & in)
{
    // Parse and validate before touching current state: a corrupt or
    // foreign plan must be rejected, never half-applied.
    Json::Value all(Json::objectValue);
    try
    {
        in >> all;
    }
    catch (const std::exception &)
    {
        return false;
    }
    // asInt() throws Json::LogicError on out-of-range values
    // (e.g. "v": 4294967296), and this check runs before the main
    // try below: guard it so a tampered header is a clean
    // rejection, not an exception escaping plugin_enable.
    try
    {
        if (!all.isObject() || !all.isMember("v") || !all["v"].isIntegral() ||
            all["v"].asInt() != kPersistVersion ||
            !all.isMember("save_dir") || !all["save_dir"].isString() ||
            !world || all["save_dir"].asString() != world->cur_savegame.save_dir ||
            !all.isMember("r") || !all["r"].isArray() ||
            !all.isMember("f") || !all["f"].isArray())
        {
            return false;
        }
    }
    catch (const std::exception &)
    {
        return false;
    }

    std::vector<room *> all_rooms;
    std::vector<furniture *> all_furniture;
    // Set only once rooms_and_corridors has been swapped to the
    // new vector: before that the catch block owns the locals,
    // after that Plan::~Plan() (or the next commit) owns them.
    bool swapped = false;
    try
    {
        // Parse into locals only; member state is replaced at the
        // single commit point below, so a rejected file (bad enum,
        // bad index, missing field) leaves the current plan intact.

        // Strict field accessors: JsonCpp's as*() silently defaults
        // missing or mistyped fields (null -> 0/""/false), which
        // would let a damaged file resume as a degenerate plan.
        auto fail = []() -> std::runtime_error
        {
            return std::runtime_error("invalid persisted plan");
        };
        auto req_object = [&fail](const Json::Value & v)
        {
            if (!v.isObject())
            {
                throw fail();
            }
        };
        auto req_str = [&fail](const Json::Value & v, const char * field)
        {
            if (!v.isMember(field) || !v[field].isString())
            {
                throw fail();
            }
            return v[field].asString();
        };
        auto opt_str = [&fail](const Json::Value & v, const char * field)
        {
            if (!v.isMember(field))
            {
                return std::string();
            }
            if (!v[field].isString())
            {
                throw fail();
            }
            return v[field].asString();
        };
        auto req_int = [&fail](const Json::Value & v, const char * field)
        {
            if (!v.isMember(field) || !v[field].isIntegral())
            {
                throw fail();
            }
            return v[field].asInt();
        };
        auto req_bool = [&fail](const Json::Value & v, const char * field)
        {
            if (!v.isMember(field) || !v[field].isBool())
            {
                throw fail();
            }
            return v[field].asBool();
        };
        auto req_array = [&fail](const Json::Value & v, const char * field) -> const Json::Value &
        {
            if (!v.isMember(field) || !v[field].isArray())
            {
                throw fail();
            }
            return v[field];
        };
        auto req_coord = [&fail, &req_array](const Json::Value & v, const char * field) -> df::coord
        {
            const Json::Value & a = req_array(v, field);
            if (a.size() < 3 || !a[0].isIntegral() || !a[1].isIntegral() || !a[2].isIntegral())
            {
                throw fail();
            }
            return df::coord(a[0].asInt(), a[1].asInt(), a[2].asInt());
        };
        auto req_index = [&fail](const Json::Value & v, size_t size) -> size_t
        {
            if (!v.isIntegral() || v.asInt() < 0 || static_cast<size_t>(v.asInt()) >= size)
            {
                throw fail();
            }
            return static_cast<size_t>(v.asInt());
        };
        auto req_int_value = [&fail](const Json::Value & v) -> int32_t
        {
            if (!v.isIntegral())
            {
                throw fail();
            }
            return v.asInt();
        };
        auto req_str_value = [&fail](const Json::Value & v) -> std::string
        {
            if (!v.isString())
            {
                throw fail();
            }
            return v.asString();
        };

        // A furniture item belongs to exactly one room's layout.
        // Reject duplicate indices: room destructors delete layout
        // furniture, so the same item in two layouts (or twice in
        // one) would double-free on cleanup or Plan destruction.
        std::unordered_set<size_t> seen_layout;
        for (unsigned int i = all["r"].size(); i > 0; i--)
        {
            all_rooms.push_back(new room(room_type::type(), df::coord(), df::coord()));
        }
        for (unsigned int i = all["f"].size(); i > 0; i--)
        {
            all_furniture.push_back(new furniture());
        }

        std::ostringstream stringify;

#define ENUM_NAMES(name, type) \
        std::map<std::string, name::type> name ## _names; \
        for (int i = 0; i < name::_ ## name ## _count; i++) \
        { \
            stringify.str(std::string()); \
            stringify.clear(); \
            stringify << name::type(i); \
            name ## _names[stringify.str()] = name::type(i); \
        }

        ENUM_NAMES(room_status, status);
        ENUM_NAMES(room_type, type);
        room_type_names["cemetary"] = room_type::cemetery;
        room_type_names["garbagepit"] = room_type::corridor;
        ENUM_NAMES(corridor_type, type);
        corridor_type_names[""] = corridor_type::corridor;
        ENUM_NAMES(farm_type, type);
        ENUM_NAMES(stockpile_type, type);
        ENUM_NAMES(nobleroom_type, type);
        nobleroom_type_names["diningroom"] = nobleroom_type::dining;
        ENUM_NAMES(outpost_type, type);
        ENUM_NAMES(location_type, type);
        ENUM_NAMES(cistern_type, type);
        ENUM_NAMES(layout_type, type);

        for (auto it = all_rooms.begin(); it != all_rooms.end(); it++)
        {
            const Json::Value & r = all["r"][Json::ArrayIndex(it - all_rooms.begin())];
            req_object(r);
            (*it)->status = room_status_names.at(req_str(r, "status"));
            (*it)->type = room_type_names.at(req_str(r, "type"));
            if (r.isMember("subtype"))
            {
                if (!r["subtype"].isString())
                {
                    throw fail();
                }
                switch ((*it)->type)
                {
                case room_type::corridor:
                    (*it)->corridor_type = corridor_type_names.at(r["subtype"].asString());
                    break;
                case room_type::farmplot:
                    (*it)->farm_type = farm_type_names.at(r["subtype"].asString());
                    break;
                case room_type::workshop:
                {
                    if (find_enum_item(&(*it)->workshop_type, r["subtype"].asString()))
                    {
                        break;
                    }
                    if (find_enum_item(&(*it)->furnace_type, r["subtype"].asString()))
                    {
                        (*it)->type = room_type::furnace;
                        break;
                    }
                    if (r["subtype"].asString() == "TradeDepot")
                    {
                        (*it)->type = room_type::tradedepot;
                        break;
                    }
                    std::string subtype(r["subtype"].asString());
                    for (auto it2 = subtype.begin(); it2 != subtype.end(); it2++)
                    {
                        if (isupper(*it2) && !(*it)->raw_type.empty())
                        {
                            (*it)->raw_type.push_back('_');
                        }
                        (*it)->raw_type.push_back(toupper(*it2));
                    }
                    (*it)->workshop_type = workshop_type::Custom;
                    break;
                }
                case room_type::stockpile:
                    (*it)->stockpile_type = stockpile_type_names.at(r["subtype"].asString());
                    break;
                case room_type::nobleroom:
                    (*it)->nobleroom_type = nobleroom_type_names.at(r["subtype"].asString());
                    break;
                case room_type::outpost:
                    (*it)->outpost_type = outpost_type_names.at(r["subtype"].asString());
                    break;
                case room_type::location:
                    (*it)->location_type = location_type_names.at(r["subtype"].asString());
                    break;
                case room_type::cistern:
                    (*it)->cistern_type = cistern_type_names.at(r["subtype"].asString());
                    break;
                default:
                    assert(r["subtype"].asString().empty());
                    break;
                }
            }
            else
            {
                if (r.isMember("corridor_type"))
                    (*it)->corridor_type = corridor_type_names.at(opt_str(r, "corridor_type"));
                if (r.isMember("farm_type"))
                    (*it)->farm_type = farm_type_names.at(opt_str(r, "farm_type"));
                if (r.isMember("stockpile_type"))
                    (*it)->stockpile_type = stockpile_type_names.at(opt_str(r, "stockpile_type"));
                if (r.isMember("nobleroom_type"))
                    (*it)->nobleroom_type = nobleroom_type_names.at(opt_str(r, "nobleroom_type"));
                if (r.isMember("outpost_type"))
                    (*it)->outpost_type = outpost_type_names.at(opt_str(r, "outpost_type"));
                if (r.isMember("location_type"))
                    (*it)->location_type = location_type_names.at(opt_str(r, "location_type"));
                if (r.isMember("cistern_type"))
                    (*it)->cistern_type = cistern_type_names.at(opt_str(r, "cistern_type"));
                if (r.isMember("workshop_type"))
                {
                    if (!find_enum_item(&(*it)->workshop_type, opt_str(r, "workshop_type")))
                    {
                        throw fail();
                    }
                }
                if (r.isMember("furnace_type"))
                {
                    if (!find_enum_item(&(*it)->furnace_type, opt_str(r, "furnace_type")))
                    {
                        throw fail();
                    }
                }
                if (r.isMember("raw_type"))
                    (*it)->raw_type = opt_str(r, "raw_type");
            }
            (*it)->comment = req_str(r, "comment");
            (*it)->min = req_coord(r, "min");
            (*it)->max = req_coord(r, "max");
            for (auto it_ = req_array(r, "accesspath").begin(); it_ != req_array(r, "accesspath").end(); it_++)
            {
                (*it)->accesspath.push_back(all_rooms[req_index(*it_, all_rooms.size())]);
            }
            for (auto it_ = req_array(r, "layout").begin(); it_ != req_array(r, "layout").end(); it_++)
            {
                size_t idx = req_index(*it_, all_furniture.size());
                if (!seen_layout.insert(idx).second)
                {
                    throw fail();
                }
                (*it)->layout.push_back(all_furniture[idx]);
            }
            (*it)->owner = req_int(r, "owner");
            (*it)->bld_id = req_int(r, "bld_id");
            (*it)->squad_id = req_int(r, "squad_id");
            (*it)->level = req_int(r, "level");
            (*it)->noblesuite = req_int(r, "noblesuite");
            if (r.isMember("queue"))
            {
                (*it)->queue = req_int_value(r["queue"]);
            }
            if (r.isMember("workshop"))
            {
                (*it)->workshop = all_rooms[req_index(r["workshop"], all_rooms.size())];
            }
            for (auto it_ = req_array(r, "users").begin(); it_ != req_array(r, "users").end(); it_++)
            {
                (*it)->users.insert(req_int_value(*it_));
            }
            (*it)->channel_enable = req_coord(r, "channel_enable");
            for (auto it_ = req_array(r, "stock_disable").begin(); it_ != req_array(r, "stock_disable").end(); it_++)
            {
                df::stockpile_list disable;
                if (!find_enum_item(&disable, req_str_value(*it_)))
                {
                    throw fail();
                }
                (*it)->stock_disable.insert(disable);
            }
            (*it)->stock_specific1 = req_bool(r, "stock_specific1");
            (*it)->stock_specific2 = req_bool(r, "stock_specific2");
            if (!r.isMember("has_users") || (!r["has_users"].isBool() && !r["has_users"].isIntegral()))
            {
                throw fail();
            }
            if (r["has_users"].isBool())
            {
                if (r["has_users"].asBool())
                {
                    switch ((*it)->type)
                    {
                        case room_type::farmplot:
                            (*it)->has_users = 13;
                            break;
                        default:
                            (*it)->has_users = 1;
                            break;
                    }
                }
                else
                {
                    (*it)->has_users = 0;
                }
            }
            else
            {
                (*it)->has_users = size_t(r["has_users"].asLargestUInt());
            }
            (*it)->furnished = req_bool(r, "furnished");
            (*it)->queue_dig = req_bool(r, "queue_dig");
            (*it)->temporary = req_bool(r, "temporary");
            (*it)->outdoor = req_bool(r, "outdoor");
            (*it)->channeled = req_bool(r, "channeled");
            if (r.isMember("build_when_accessible"))
            {
                (*it)->build_when_accessible = req_bool(r, "build_when_accessible");
            }
            if (r.isMember("required_value"))
            {
                (*it)->required_value = req_int_value(r["required_value"]);
            }
            if (r.isMember("data1"))
            {
                (*it)->data1 = req_int_value(r["data1"]);
            }
            if (r.isMember("data2"))
            {
                (*it)->data2 = req_int_value(r["data2"]);
            }
        }

        for (auto it = all_furniture.begin(); it != all_furniture.end(); it++)
        {
            const Json::Value & f = all["f"][Json::ArrayIndex(it - all_furniture.begin())];
            req_object(f);
            if (f.isMember("type"))
            {
                (*it)->type = layout_type_names.at(req_str(f, "type"));
            }
            else
            {
                if (!f.isMember("item") || !f["item"].isString())
                {
                    throw fail();
                }
                if (f["item"].asString() == "")
                {
                    (*it)->type = layout_type::none;
                }
                else if (f["item"].asString() == "archerytarget")
                {
                    (*it)->type = layout_type::archery_target;
                }
                else if (f["item"].asString() == "armorstand")
                {
                    (*it)->type = layout_type::armor_stand;
                }
                else if (f["item"].asString() == "bed")
                {
                    (*it)->type = layout_type::bed;
                }
                else if (f["item"].asString() == "bookcase")
                {
                    (*it)->type = layout_type::bookcase;
                }
                else if (f["item"].asString() == "cabinet")
                {
                    (*it)->type = layout_type::cabinet;
                }
                else if (f["item"].asString() == "chair")
                {
                    (*it)->type = layout_type::chair;
                }
                else if (f["item"].asString() == "chest")
                {
                    (*it)->type = layout_type::chest;
                }
                else if (f["item"].asString() == "coffin")
                {
                    (*it)->type = layout_type::coffin;
                }
                else if (f["item"].asString() == "door")
                {
                    (*it)->type = layout_type::door;
                }
                else if (f["item"].asString() == "floodgate")
                {
                    (*it)->type = layout_type::floodgate;
                }
                else if (f["item"].asString() == "gear_assembly")
                {
                    (*it)->type = layout_type::gear_assembly;
                }
                else if (f["item"].asString() == "hatch")
                {
                    (*it)->type = layout_type::hatch;
                }
                else if (f["item"].asString() == "hive")
                {
                    (*it)->type = layout_type::hive;
                }
                else if (f["item"].asString() == "nestbox")
                {
                    (*it)->type = layout_type::nest_box;
                }
                else if (f["item"].asString() == "roller")
                {
                    (*it)->type = layout_type::roller;
                }
                else if (f["item"].asString() == "table")
                {
                    (*it)->type = layout_type::table;
                }
                else if (f["item"].asString() == "tractionbench")
                {
                    (*it)->type = layout_type::traction_bench;
                }
                else if (f["item"].asString() == "trap")
                {
                    if (!f.isMember("subtype") || !f["subtype"].isString())
                    {
                        throw fail();
                    }
                    if (f["subtype"].asString() == "cage")
                    {
                        (*it)->type = layout_type::cage_trap;
                    }
                    else if (f["subtype"].asString() == "lever")
                    {
                        (*it)->type = layout_type::lever;
                    }
                    else if (f["subtype"].asString() == "trackstop")
                    {
                        (*it)->type = layout_type::track_stop;
                    }
                    else
                    {
                        throw fail();
                    }
                }
                else if (f["item"].asString() == "vertical_axle")
                {
                    (*it)->type = layout_type::vertical_axle;
                }
                else if (f["item"].asString() == "weaponrack")
                {
                    (*it)->type = layout_type::weapon_rack;
                }
                else if (f["item"].asString() == "well")
                {
                    (*it)->type = layout_type::well;
                }
                else
                {
                    throw fail();
                }
            }
            if (!find_enum_item(&(*it)->construction, req_str(f, "construction")) ||
                !find_enum_item(&(*it)->dig, req_str(f, "dig")))
            {
                throw fail();
            }
            (*it)->bld_id = req_int(f, "bld_id");
            (*it)->pos.x = req_int(f, "x");
            (*it)->pos.y = req_int(f, "y");
            (*it)->pos.z = req_int(f, "z");
            if (f.isMember("target"))
            {
                (*it)->target = all_furniture[req_index(f["target"], all_furniture.size())];
            }
            for (auto it_ = req_array(f, "users").begin(); it_ != req_array(f, "users").end(); it_++)
            {
                (*it)->users.insert(req_int_value(*it_));
            }
            if (!f.isMember("has_users") || (!f["has_users"].isBool() && !f["has_users"].isIntegral()))
            {
                throw fail();
            }
            if (f["has_users"].isBool())
            {
                if (f["has_users"].asBool())
                {
                    switch ((*it)->type)
                    {
                        case layout_type::archery_target:
                            (*it)->has_users = 10;
                            break;
                        case layout_type::weapon_rack:
                            (*it)->has_users = 4;
                            break;
                        case layout_type::chair:
                            (*it)->has_users = 2;
                            break;
                        case layout_type::table:
                            (*it)->has_users = 2;
                            break;
                        default:
                            (*it)->has_users = 1;
                            break;
                    }
                }
                else
                {
                    (*it)->has_users = 0;
                }
            }
            else
            {
                (*it)->has_users = size_t(f["has_users"].asLargestUInt());
            }
            (*it)->ignore = req_bool(f, "ignore");
            (*it)->makeroom = req_bool(f, "makeroom");
            (*it)->internal = req_bool(f, "internal");
            if (f.isMember("comment"))
            {
                (*it)->comment = req_str(f, "comment");
            }
            else if (f.isMember("way") && f["way"].isString() && !f["way"].asString().empty())
            {
                (*it)->comment = f["way"].asString();
                (*it)->internal = (*it)->comment == "in";
            }
        }

        // All records validated: commit. Replace member state
        // atomically and rebuild the derived indexes.
        if (!all.isMember("entrance"))
        {
            throw fail();
        }
        room * new_entrance = all_rooms[req_index(all["entrance"], all_rooms.size())];
        for (auto it = rooms_and_corridors.begin(); it != rooms_and_corridors.end(); it++)
        {
            delete *it;
        }
        rooms_and_corridors = all_rooms;
        swapped = true;
        fort_entrance = new_entrance;
        selected_room = nullptr;
        single_room_done = false;
        room_category.clear();
        room_by_z.clear();
        categorize_all();

        // Restore the runtime progress state Plan::update() relies on.
        // dig_next_room() skips dug/finished/designated rooms, so a
        // fresh dig_order with dig_next == 0 is safe: only undug rooms
        // can be (re)designated, never duplicating existing jobs.
        setup_done = true;
        layout_rejected = false;
        blocked_reason.clear();
        build_dig_order();
        selected_room = nullptr;
        single_room_done = false;
        for (room *r : dig_order)
        {
            if (r->status == room_status::dig)
            {
                selected_room = r;
            }
            else if (r->status == room_status::dug || r->status == room_status::finished)
            {
                single_room_done = true;
                if (!selected_room)
                {
                    selected_room = r;
                }
            }
        }
        return true;
    }
    catch (const std::exception &)
    {
        // Reject rather than leave a half-populated plan behind.
        // Before the swap, member state was not touched, so only
        // the locally built objects need freeing: room destructors
        // delete their layout furniture, so skip furniture already
        // owned by a room to avoid double-free. After the swap the
        // new rooms belong to the member vector and are freed by
        // Plan::~Plan() or the next commit.
        if (swapped)
        {
            return false;
        }
        std::unordered_set<furniture *> owned;
        for (room * r : all_rooms)
        {
            for (furniture * f : r->layout)
            {
                owned.insert(f);
            }
            delete r;
        }
        for (furniture * f : all_furniture)
        {
            if (!owned.count(f))
            {
                delete f;
            }
        }
        return false;
    }
}
