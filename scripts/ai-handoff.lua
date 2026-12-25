-- ai-handoff: manual-embark -> df-ai handoff watcher.
--
-- Purpose: after a human embarks (scripted input cannot drive the
-- 53.18 pre-game screens; see plans/df-ai-automatic-embark.md), wait
-- until viewscreen_dwarfmodest is up with a loaded map, then run
-- `enable df-ai` once and stop. The game is left unpaused; pause it
-- with the `pause` script if a paused handoff is wanted.
--
-- Usage: start it from the title screen (or any time before the
-- map loads) with `ai-handoff`. It polls every 60 frames, times
-- out after TIMEOUT_FRAMES, and writes handoff_status.json to the
-- DF root. Starting it twice is refused while a watcher is active.
--
-- Harness constraint: `dfhack-run <script> <args>` drops trailing
-- script arguments, so this script takes no subcommands and uses
-- no CLI parameters.

local POLL_FRAMES = 60
local TIMEOUT_FRAMES = 36000 -- ~10 minutes at 60 fps

local STATUS_FILE = 'handoff_status.json'

local function write_status(result, reason)
    local ok, err = pcall(function()
        local json = require('json')
        json.encode_file({
            result = result,
            reason = reason,
            tick = dfhack.getTickCount(),
        }, STATUS_FILE)
    end)
    if not ok then
        print('[ai-handoff] could not write ' .. STATUS_FILE .. ': ' .. tostring(err))
    end
end

local function is_dfai_enabled()
    local output = dfhack.run_command_silent('plug', 'df-ai')
    -- plug output row: "df-ai  loaded  1  enabled" / "disabled" / "n/a"
    local state = string.match(output, '%sdf%-ai%s+%S+%s+%d+%s+(%S+)')
    return state == 'enabled'
end

local function is_ready()
    local ok, ready = pcall(function()
        if not dfhack.isWorldLoaded() or not dfhack.isMapLoaded() then
            return false
        end
        -- Search the whole viewscreen stack for dwarfmode instead of
        -- inspecting only the deepest child screen: a sub-screen
        -- (units/job management, ...) open over dwarfmode must not
        -- stall the watcher until it is closed. The depth argument
        -- 0 means "all screens" (the default 1 checks only the
        -- current screen).
        return dfhack.gui.getViewscreenByType(df.viewscreen_dwarfmodest, 0) ~= nil
    end)
    return ok and ready == true
end

local function finish(result, reason)
    dfhack.ai_handoff_active = nil
    print('[ai-handoff] ' .. result .. ': ' .. reason)
    write_status(result, reason)
end

local function enable_dfai()
    if is_dfai_enabled() then
        return finish('ok', 'df-ai already enabled')
    end
    dfhack.run_command_silent('enable', 'df-ai')
    -- Verify with `plug` rather than interpreting the command_result
    -- enum, whose Lua representation varies by build.
    if is_dfai_enabled() then
        return finish('ok', 'df-ai enabled')
    end
    finish('failed', 'enable df-ai issued but plug still reports it not enabled')
end

local function poll(remaining)
    -- ai-handoff-stop clears this flag; the pending callback then
    -- exits silently instead of enabling df-ai later.
    if not dfhack.ai_handoff_active then
        return
    end
    if remaining <= 0 then
        return finish('failed', 'timeout waiting for dwarfmode with loaded map')
    end
    if is_ready() then
        return enable_dfai()
    end
    dfhack.timeout(POLL_FRAMES, 'frames', function() poll(remaining - 1) end)
end

if dfhack.ai_handoff_active then
    print('[ai-handoff] already running; refusing duplicate start')
    return
end
dfhack.ai_handoff_active = true
print('[ai-handoff] watching for dwarfmode with loaded map (timeout ' .. TIMEOUT_FRAMES .. ' frames)')
dfhack.timeout(POLL_FRAMES, 'frames', function() poll(TIMEOUT_FRAMES // POLL_FRAMES) end)
