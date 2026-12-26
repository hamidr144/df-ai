// a dwarf fortress autonomous artificial intelligence (more or less)

#include "dfhack_shared.h"

#include "git-describe.h"
#define NO_DFHACK_VERSION_MACROS
#include "DFHackVersion.h"
#include "df-ai-git-describe.h"
#include "modules/World.h"

#include "blueprint.h"
#include "ai.h"
#include "config.h"

#include <fstream>
#include <memory>

DFHACK_PLUGIN("df-ai");
DFHACK_PLUGIN_IS_ENABLED(enabled);

// the single-room AI engine. Created on `enable df-ai` with a
// loaded map, driven from plugin_onupdate, and dropped on disable or
// map/world unload. No other AI systems are instantiated.
std::unique_ptr<AI> dwarfAI;

command_result ai_command(color_ostream & out, std::vector<std::string> & args);

// Mandatory init function. If you have some global state, create it here.
DFhackCExport command_result plugin_init(color_ostream & out, std::vector<PluginCommand> & commands)
{
    // Read-only on a clean profile: load() keeps constructor defaults
    // when dfhack-config/df-ai.json is missing and never writes.
    config.load(out);
    commands.push_back(PluginCommand(
        "ai",
        "Dwarf Fortress + Artificial Intelligence",
        ai_command,
        false,
        "ai\n"
        "  Shows the status of the AI. Use enable df-ai to enable the AI.\n"
        "ai version\n"
        "  Shows information that uniquely identifies this build of df-ai.\n"
        "ai validate\n"
        "  Validates the installed blueprints. Works while the plugin is disabled.\n"
        "ai validate <file>\n"
        "  Validates the installed blueprints and writes the room layouts to <file>.\n"
        "ai reset\n"
        "  Deletes the saved plan for the current save (df-ai-plan.dat),\n"
        "  so the next enable places a fresh layout. Only while disabled.\n"
        "ai unpause\n"
        "  Clears pending announcements and unpauses. Only while enabled.\n"
    ));

    return CR_OK;
}

// This is called right before the plugin library is removed from memory.
DFhackCExport command_result plugin_shutdown(color_ostream & out)
{
    if (dwarfAI && dwarfAI->persist(out) != CR_OK)
    {
        out << "df-ai: persist failed on shutdown." << std::endl;
    }
    enabled = false;
    dwarfAI.reset();
    return CR_OK;
}

DFhackCExport command_result plugin_enable(color_ostream & out, bool enable)
{
    if (!enable)
    {
        if (dwarfAI && dwarfAI->persist(out) != CR_OK)
        {
            out << "df-ai: persist failed on disable." << std::endl;
        }
        enabled = false;
        dwarfAI.reset();
        return CR_OK;
    }

    if (!Core::getInstance().isMapLoaded())
    {
        enabled = false;
        dwarfAI.reset();
        out << "df-ai: refusing to enable: no map is loaded." << std::endl;
        return CR_FAILURE;
    }

    if (dwarfAI)
    {
        // Already enabled: do not re-run startup(), which would
        // re-place the layout and bypass the update retry throttle.
        enabled = true;
        return CR_OK;
    }
    dwarfAI.reset(new AI());
    // Plan::startup() always returns CR_OK with a map loaded; an
    // unsuitable site is reported through `ai` status, not here.
    if (dwarfAI->startup(out) != CR_OK)
    {
        enabled = false;
        dwarfAI.reset();
        return CR_FAILURE;
    }

    enabled = true;
    return CR_OK;
}

void ai_version(std::ostream & out, bool html)
{
#ifdef DFHACK64
    constexpr int bits = 64;
#else
    constexpr int bits = 32;
#endif
#if defined(WIN32)
    constexpr const char *os = "Windows";
#elif defined(_LINUX)
    constexpr const char *os = "Linux";
#elif defined(_DARWIN)
    constexpr const char *os = "Mac";
#else
#error Unknown operating system.
#endif
    const char *br = html ? "<br/>" : "\n";
    auto commit = [&out, br, html](const std::string & name, const std::string & repo, const std::string & commit)
    {
        out << "  " << name << " ";
        if (html)
        {
            out << "<a href=\"https://github.com/" << repo << "/commit/" << commit << "\">" << commit << "</a>";
        }
        else
        {
            out << commit;
        }
        out << br;
    };
    out << "Dwarf Fortress " << DFHack::Version::df_version() << br;
    out << "  " << os << " " << bits << "-bit" << br;
    out << "df-ai " << DF_AI_GIT_DESCRIPTION;
    if (*DFHACK_BUILD_ID)
        out << " (Build ID: " << DFHACK_BUILD_ID << ")";
    out << br;
    commit("code", "BenLubar/df-ai", DF_AI_GIT_COMMIT);
    out << "DFHack " << DFHack::Version::git_description();
    if (*DFHack::Version::dfhack_build_id())
        out << " (Build ID: " << DFHack::Version::dfhack_build_id() << ")";
    out << br;
    commit("library", "DFHack/dfhack", DFHack::Version::git_commit());
    commit("structures", "DFHack/df-structures", DFHack::Version::git_xml_commit());

    out << "Custom version by Hamidr" << br;
    out << std::flush;
}

command_result ai_command(color_ostream & out, std::vector<std::string> & args)
{
    // `ai validate` must work while the plugin is disabled and with no map
    // loaded, so handle it before any enable/map gating (there is none for
    // the other subcommands in this build, and none must be added above
    // this branch). It only parses the installed blueprint files; it does
    // not start the AI engine or touch the game world.
    if (!args.empty() && args[0] == "validate")
    {
        if (args.size() > 2)
        {
            return CR_WRONG_USAGE;
        }

        blueprints_t blueprints(out);

        if (args.size() == 2)
        {
            std::ofstream f(args[1]);
            if (!f.good())
            {
                out << "df-ai: cannot write room layouts to " << args[1] << std::endl;
                return CR_FAILURE;
            }
            blueprints.write_rooms(f);
            if (f.fail())
            {
                out << "df-ai: failed writing room layouts to " << args[1] << std::endl;
                return CR_FAILURE;
            }
        }

        return blueprints.is_valid ? CR_OK : CR_FAILURE;
    }

    if (args.size() == 1 && args[0] == "version")
    {
        ai_version(out);
        return CR_OK;
    }

    if (args.size() == 1 && args[0] == "reset")
    {
        if (dwarfAI)
        {
            out << "df-ai: refusing reset while enabled; disable df-ai first." << std::endl;
            return CR_FAILURE;
        }
        // Recovery path for a present-but-incompatible saved plan,
        // which otherwise blocks enable forever. The next enable
        // then places a fresh layout (still refused while dig
        // designations survive, as before).
        return Plan::unpersist(out) == CR_OK ? CR_OK : CR_FAILURE;
    }

    if (args.size() == 1 && args[0] == "unpause")
    {
        if (!dwarfAI)
        {
            out << "df-ai is disabled" << std::endl;
            return CR_FAILURE;
        }
        bool unpaused = dwarfAI->unpause();
        out << "df-ai: " << (unpaused ? "unpaused" : "unpause failed") << ", paused=" << (World::ReadPauseState() ? "yes" : "no") << std::endl;
        return unpaused ? CR_OK : CR_FAILURE;
    }

    if (args.empty())
    {
        out << "df-ai is " << (enabled ? "enabled" : "disabled") << std::endl;
        out << "World loaded: " << (Core::getInstance().isWorldLoaded() ? "yes" : "no") << std::endl;
        out << "Map loaded: " << (Core::getInstance().isMapLoaded() ? "yes" : "no") << std::endl;
        if (dwarfAI)
        {
            // Citizen/tick helper plus the single-room plan
            // state; read-only, issues no orders.
            out << dwarfAI->status() << std::endl;
        }
        else
        {
            out << "Digging and construction are inactive (enable df-ai in a loaded fortress to start it)." << std::endl;
        }
        return CR_OK;
    }

    return CR_WRONG_USAGE;
}

DFhackCExport command_result plugin_onstatechange(color_ostream & out, state_change_event event)
{
    if ((event == SC_BEGIN_UNLOAD || event == SC_MAP_UNLOADED) && dwarfAI)
    {
        // Save while the world is still current so the plan can be
        // resumed after a reload of this save. SC_MAP_UNLOADED is
        // the save->quit-to-title->reload path: SC_BEGIN_UNLOAD
        // only fires when the plugin itself is unloaded, and the
        // old code dropped dwarfAI on map unload without saving.
        if (dwarfAI->persist(out) != CR_OK)
        {
            out << "df-ai: persist failed on unload." << std::endl;
        }
    }
    if (event == SC_MAP_UNLOADED || event == SC_WORLD_UNLOADED || event == SC_BEGIN_UNLOAD)
    {
        enabled = false;
        dwarfAI.reset();
    }
    // Auto-unpause only when pauses are disallowed; the default
    // allow_pause=true leaves pausing (and the operator path)
    // untouched. SC_PAUSED is not an unload event, so dwarfAI is
    // still the instance that was enabled when this fires.
    if (event == SC_PAUSED && dwarfAI && !config.allow_pause)
    {
        dwarfAI->unpause();
    }

    return CR_OK;
}

DFhackCExport command_result plugin_onupdate(color_ostream & out)
{
    // One throttled pass (Plan::update enforces the 120-tick interval);
    // refreshes citizens, drives the single-room designation and, when
    // config.camera is on, centres the view on the follow target.
    // No synthetic input.
    if (enabled && dwarfAI)
    {
        try
        {
            dwarfAI->update(out);
        }
        catch (const DFHack::Error::All & e)
        {
            // DFHack API checks (CHECK_INVALID_ARGUMENT etc.) throw;
            // an uncaught throw here aborts the whole game. Report
            // and keep the plugin alive instead.
            out << "df-ai: update aborted: " << e.what() << std::endl;
        }
    }
    return CR_OK;
}
