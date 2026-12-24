#include "blueprint.h"

#include "modules/Filesystem.h"

template<typename T>
static T *load_json(const std::string & filename, const std::string & type, const std::string & name, std::string & error)
{
    error.clear();
    std::ifstream f(filename);
    Json::Value val;
    Json::CharReaderBuilder b;
    if (Json::parseFromStream(b, f, &val, &error))
    {
        if (f.good())
        {
            if (val.isObject())
            {
                T *t = new T(type, name);
                if (t->apply(val, error))
                {
                    return t;
                }
                delete t;
            }
            else
            {
                error = "must be a JSON object";
            }
        }
        else
        {
            error = "error reading file";
        }
    }
    error = filename + ": " + error;
    return nullptr;
}

template<typename T>
void load_objects(color_ostream & out, const std::string & subtype, std::function<void(const std::string & type, const std::string & name, T *t)> store)
{
    std::string error;
    std::vector<std::filesystem::path> types;
    if (!Filesystem::listdir(std::filesystem::path("df-ai-blueprints/rooms/") / subtype, types))
    {
        for (auto & type : types)
        {
            if (type.has_extension())
            {
                continue;
            }

            std::vector<std::filesystem::path> names;
            if (!Filesystem::listdir(std::filesystem::path("df-ai-blueprints/rooms/") / subtype / type, names))
            {
                for (auto & name : names)
                {
                    if (name.extension() != ".json")
                    {
                        continue;
                    }

                    std::string path = (std::filesystem::path("df-ai-blueprints/rooms/") / subtype / type / name).string();
                    std::string base_name = name.stem().string();

                    if (auto t = load_json<T>(path, type.string(), base_name, error))
                    {
                        store(type.string(), base_name, t);
                    }
                    else
                    {
                        out.printerr("{}\n", error);
                    }
                }
            }
        }
    }
}

blueprints_t::blueprints_t(color_ostream & out) : is_valid(true)
{
    if (!Filesystem::isdir("df-ai-blueprints"))
    {
        is_valid = false;
        out.printerr("The df-ai-blueprints folder is missing! Download it from https://github.com/BenLubar/df-ai/releases to use the new scriptable blueprint system.\n");
        out.printerr("The df-ai-blueprints folder should be inside {}.\n", Filesystem::getcwd().string());
        return;
    }

    std::map<std::string, std::pair<std::vector<std::pair<std::string, room_template *>>, std::vector<std::pair<std::string, room_instance *>>>> rooms;

    load_objects<room_template>(out, "templates", [&rooms](const std::string & type, const std::string & name, room_template *tmpl)
    {
        rooms[type].first.push_back(std::make_pair(name, tmpl));
    });
    load_objects<room_instance>(out, "instances", [&rooms](const std::string & type, const std::string & name, room_instance *inst)
    {
        rooms[type].second.push_back(std::make_pair(name, inst));
    });

    std::string error;
    for (auto & type : rooms)
    {
        auto & rbs = blueprints[type.first];
        rbs.reserve(type.second.first.size() * type.second.second.size());
        if (type.second.first.empty())
        {
            is_valid = false;
            out.printerr("{}: no templates\n", type.first);
        }
        if (type.second.second.empty())
        {
            is_valid = false;
            out.printerr("{}: no instances\n", type.first);
        }
        for (auto tmpl : type.second.first)
        {
            for (auto inst : type.second.second)
            {
                if (inst.second->blacklist.count(tmpl.first))
                {
                    continue;
                }

                room_blueprint *rb = new room_blueprint(tmpl.second, inst.second);
                if (!rb->apply(error))
                {
                    is_valid = false;
                    out.printerr("{} + {}: {}\n", tmpl.first, inst.first, error);
                    delete rb;
                    continue;
                }
                if (rb->warn(error))
                {
                    is_valid = false;
                    out.printerr("{} + {}: {}\n", tmpl.first, inst.first, error);
                }
                rbs.push_back(rb);
            }
            delete tmpl.second;
        }
        for (auto inst : type.second.second)
        {
            delete inst.second;
        }
    }

    std::vector<std::filesystem::path> names;
    if (!Filesystem::listdir("df-ai-blueprints/plans", names))
    {
        for (auto & name : names)
        {
            if (name.extension() != ".json")
            {
                continue;
            }

            std::string path = (std::filesystem::path("df-ai-blueprints/plans/") / name).string();

            if (auto plan = load_json<blueprint_plan_template>(path, "plan", name.stem().string(), error))
            {
                plans[name.stem().string()] = plan;
            }
            else
            {
                is_valid = false;
                out.printerr("{}\n", error);
            }
        }
    }
}

blueprints_t::~blueprints_t()
{
    for (auto & type : blueprints)
    {
        for (auto rb : type.second)
        {
            delete rb;
        }
    }

    for (auto & plan : plans)
    {
        delete plan.second;
    }
}

void blueprints_t::write_rooms(std::ostream & f)
{
    for (auto & type : blueprints)
    {
        for (auto rb : type.second)
        {
            f << rb->type << " / " << rb->tmpl_name << " / " << rb->name << std::endl;
            rb->write_layout(f);
            f << std::endl;
        }
    }
}
