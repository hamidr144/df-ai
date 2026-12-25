-- ai-embark-log: read-only embark instrumentation (df-ai automatic-embark
-- plan, Task 1 / Stage 0).
--
-- Registers dfhack.onStateChange handlers for SC_VIEWSCREEN_CHANGED,
-- SC_WORLD_LOADED and SC_MAP_LOADED. On each transition it prints, and
-- appends to df-ai-embark-log.txt in the DF folder (relative path, append
-- mode, like df-ai-debug.log), the viewscreen _type, the focus strings
-- from dfhack.gui.getFocusStrings, and the key fields for that screen.
-- Every field access is pcall-guarded: a missing or unreadable field is
-- recorded as "<absent>" instead of raising an error.
--
-- Read-only: this script never writes a viewscreen field and never feeds
-- input. It observes only.
--
-- Field names were verified against the DFHack 53.18-r1 XML
-- (df.d_interface.xml, df.plotinfo.xml, df.dfhack.xml). Correction to
-- the original field list: animating_quick_start_timer and
-- setting_up_map_timer are fields of viewscreen_choose_start_sitest
-- (df.d_interface.xml:6665-6666), not of viewscreen_setupdwarfgamest
-- (df.d_interface.xml:6781-6871, which only has preparing_map_timer).
-- They are therefore logged under viewscreen_choose_start_sitest.
--
-- Start: run `ai-embark-log` (or `ai-embark-log start` / `enable`).
-- Stop: run `ai-embark-log` again -- re-running toggles the logger off
-- and unregisters the handler. This is the primary stop path because
-- the harness drops trailing dfhack-run script arguments. When run from
-- the in-game DFHack console, `ai-embark-log stop` (or `disable`) also
-- stops it. Running it twice never double-registers: the handler is
-- stored under one fixed key in dfhack.onStateChange, and a
-- _G._dfai_embark_log_active flag guards re-entry.

local LOG_PATH = 'df-ai-embark-log.txt'
local GLOBAL_KEY = 'ai-embark-log'
local ABSENT = '<absent>'
local PREVIEW_MAX = 8

-- Event codes, verified in dfhack/library/lua/dfhack.lua:84-88.
-- Fall back to the numeric values if the globals are not defined.
local EV_WORLD_LOADED = SC_WORLD_LOADED or 0
local EV_MAP_LOADED = SC_MAP_LOADED or 2
local EV_VIEWSCREEN_CHANGED = SC_VIEWSCREEN_CHANGED or 4

local function emit(line)
    print(line)
    -- Open per line in append mode so the log survives a crash and no
    -- stale handle is held across world/map unloads.
    local ok, fh = pcall(io.open, LOG_PATH, 'a')
    if ok and fh then
        pcall(function() fh:write(line, '\n') end)
        fh:close()
    end
end

local function timestamp()
    local tick = ABSENT
    local ok, value = pcall(function() return dfhack.getTickCount() end)
    if ok and value ~= nil then
        tick = tostring(value)
    end
    return os.date('%Y-%m-%d %H:%M:%S') .. ' tick=' .. tick
end

-- pcall-safe field access: error or nil becomes "<absent>".
local function safe_get(obj, key)
    if obj == nil then
        return ABSENT
    end
    local ok, value = pcall(function() return obj[key] end)
    if not ok or value == nil then
        return ABSENT
    end
    return value
end

local function get_df_type(name)
    local ok, value = pcall(function() return df[name] end)
    if ok then
        return value
    end
    return nil
end

local function is_type(type_obj, scr)
    if type_obj == nil or scr == nil then
        return false
    end
    local ok, result = pcall(function() return type_obj:is_instance(scr) end)
    return ok and result == true
end

local function fmt_value(value)
    if value == nil or value == ABSENT then
        return ABSENT
    end
    local kind = type(value)
    if kind == 'number' or kind == 'boolean' or kind == 'string' then
        return tostring(value)
    end
    if kind == 'table' then
        local ok, count = pcall(function() return value.count end)
        if ok and type(count) == 'number' then
            return '<table count=' .. tostring(count) .. '>'
        end
        return '<compound>'
    end
    return '<compound>'
end

-- Resolve an enum value to "Name (value)" when the enum table can be
-- indexed by value (as in hide-tutorials.lua); fall back to the number.
local function fmt_enum(enum_name, value)
    if value == nil or value == ABSENT or type(value) ~= 'number' then
        return fmt_value(value)
    end
    if enum_name ~= nil then
        local ok, name = pcall(function()
            return get_df_type(enum_name)[value]
        end)
        if ok and type(name) == 'string' and name ~= '' then
            return name .. ' (' .. tostring(value) .. ')'
        end
    end
    return tostring(value)
end

local function vector_count(value)
    local ok, count = pcall(function() return value.count end)
    if ok and type(count) == 'number' then
        return count
    end
    local ok2, len = pcall(function() return #value end)
    if ok2 and type(len) == 'number' then
        return len
    end
    return nil
end

-- Vectors / static-arrays: report the count and preview the first few
-- entries instead of dumping whole (possibly large) arrays.
local function fmt_vector(value)
    if value == nil or value == ABSENT then
        return ABSENT
    end
    local count = vector_count(value)
    if count == nil then
        return '<vector>'
    end
    local parts = {}
    for i = 1, math.min(count, PREVIEW_MAX) do
        local ok, item = pcall(function() return value[i] end)
        if ok and item ~= nil then
            parts[#parts + 1] = fmt_value(item)
        else
            parts[#parts + 1] = ABSENT
        end
    end
    local suffix = ''
    if count > PREVIEW_MAX then
        suffix = (' ... (+%d more)'):format(count - PREVIEW_MAX)
    end
    return ('count=%d [%s]%s'):format(count, table.concat(parts, ', '), suffix)
end

-- coord2d (df.dfhack.xml:578-581): x, y.
local function fmt_coord(coord)
    if coord == nil or coord == ABSENT then
        return ABSENT
    end
    local x = safe_get(coord, 'x')
    local y = safe_get(coord, 'y')
    if x == ABSENT or y == ABSENT then
        return ABSENT
    end
    return '(' .. tostring(x) .. ',' .. tostring(y) .. ')'
end

local function field(name, rendered)
    emit('  ' .. name .. '=' .. rendered)
end

local function scalar_field(scr, name)
    field(name, fmt_value(safe_get(scr, name)))
end

local function enum_field(scr, name, enum_name)
    field(name, fmt_enum(enum_name, safe_get(scr, name)))
end

local function vector_field(scr, name)
    field(name, fmt_vector(safe_get(scr, name)))
end

-- viewscreen_titlest (df.d_interface.xml:6351-6423)
local function log_titlest(scr)
    vector_field(scr, 'menu_line_id')
    scalar_field(scr, 'selected')
    enum_field(scr, 'mode', 'title_mode_type')
end

-- viewscreen_new_regionst (df.d_interface.xml:6092-6179)
local function log_new_region(scr)
    scalar_field(scr, 'doing_simple_params')
    scalar_field(scr, 'simple_world_size')
    scalar_field(scr, 'simple_history')
    scalar_field(scr, 'simple_civ_num')
    scalar_field(scr, 'simple_site_cap')
    scalar_field(scr, 'simple_beast')
    scalar_field(scr, 'simple_savagery')
    scalar_field(scr, 'simple_real_world_extinct')
    scalar_field(scr, 'simple_minerals')
    scalar_field(scr, 'enter_seed')
    scalar_field(scr, 'editing_seed')
    scalar_field(scr, 'stage_count')
    enum_field(scr, 'raw_load_stage', 'new_region_raw_load_stage_type')
    scalar_field(scr, 'reject_dialogue')
end

-- viewscreen_choose_game_typest (df.d_interface.xml:6621-6624)
local function log_choose_game_type(scr)
    vector_field(scr, 'gametypes')
end

-- warn_flag bitfield (df.d_interface.xml:6647-6658), as in
-- scripts/gui/embark-anywhere.lua: flags are read as booleans.
local function fmt_warn_flags(scr)
    local flags = safe_get(scr, 'warn_flags')
    if flags == ABSENT then
        return ABSENT
    end
    local names = {
        'GENERIC', 'WATER_TABLE', 'HEAVY_WATER_TABLE', 'SALT_WATER',
        'LARGE', 'SMALL', 'DEAD_CIV', 'SAVAGE', 'EVIL', 'UNDEAD',
    }
    local on = {}
    for _, name in ipairs(names) do
        if safe_get(flags, name) == true then
            on[#on + 1] = name
        end
    end
    if #on == 0 then
        return 'none'
    end
    return table.concat(on, ',')
end

-- viewscreen_choose_start_sitest (df.d_interface.xml:6660-6767);
-- location is embark_location (df.plotinfo.xml:506-513).
local function log_choose_start_site(scr)
    enum_field(scr, 'page', 'choose_start_site_view_mode')
    local location = safe_get(scr, 'location')
    field('location.region_pos',
        location == ABSENT and ABSENT or fmt_coord(safe_get(location, 'region_pos')))
    field('location.embark_pos_min',
        location == ABSENT and ABSENT or fmt_coord(safe_get(location, 'embark_pos_min')))
    field('location.embark_pos_max',
        location == ABSENT and ABSENT or fmt_coord(safe_get(location, 'embark_pos_max')))
    vector_field(scr, 'find_param')
    scalar_field(scr, 'find_results')
    scalar_field(scr, 'choosing_civilization')
    scalar_field(scr, 'choosing_embark')
    field('warn_flags', fmt_warn_flags(scr))
    -- Present on this screen, absent from viewscreen_setupdwarfgamest.
    scalar_field(scr, 'animating_quick_start_timer')
    scalar_field(scr, 'setting_up_map_timer')
end

-- language_name (df.language.xml:202-216): has_name, first_name.
local function fmt_language_name(value)
    if value == nil or value == ABSENT then
        return ABSENT
    end
    return ('has_name=%s first_name=%s'):format(
        fmt_value(safe_get(value, 'has_name')),
        fmt_value(safe_get(value, 'first_name')))
end

-- viewscreen_setupdwarfgamest (df.d_interface.xml:6781-6871)
local function log_setup_dwarf_game(scr)
    scalar_field(scr, 'initial_selection')
    scalar_field(scr, 'mode')
    scalar_field(scr, 'points_remaining')
    local difficulty = safe_get(scr, 'difficulty')
    if difficulty == ABSENT then
        field('difficulty', ABSENT)
    else
        field('difficulty.difficulty_enemies',
            fmt_enum('setting_difficulty_enemies_type', safe_get(difficulty, 'difficulty_enemies')))
        field('difficulty.difficulty_economy',
            fmt_enum('setting_difficulty_economy_type', safe_get(difficulty, 'difficulty_economy')))
    end
    field('fort_name', fmt_language_name(safe_get(scr, 'fort_name')))
    field('group_name', fmt_language_name(safe_get(scr, 'group_name')))
    local start_symbol = safe_get(scr, 'start_symbol')
    if start_symbol == ABSENT then
        field('start_symbol', ABSENT)
    else
        field('start_symbol',
            ('id=%s subid=%s elements=%s'):format(
                fmt_value(safe_get(start_symbol, 'id')),
                fmt_value(safe_get(start_symbol, 'subid')),
                fmt_vector(safe_get(start_symbol, 'elements'))))
    end
    vector_field(scr, 's_unit')
    vector_field(scr, 'objection')
    scalar_field(scr, 'embark_confirmation')
    scalar_field(scr, 'preparing_map_timer')
end

local function log_screen_fields(scr)
    if scr == nil then
        return
    end
    if is_type(get_df_type('viewscreen_titlest'), scr) then
        log_titlest(scr)
    elseif is_type(get_df_type('viewscreen_new_regionst'), scr) then
        log_new_region(scr)
    elseif is_type(get_df_type('viewscreen_choose_game_typest'), scr) then
        log_choose_game_type(scr)
    elseif is_type(get_df_type('viewscreen_choose_start_sitest'), scr) then
        log_choose_start_site(scr)
    elseif is_type(get_df_type('viewscreen_setupdwarfgamest'), scr) then
        log_setup_dwarf_game(scr)
    end
    -- Unknown screens: the header line above still records _type and
    -- focus, which is what Task 1 diffing needs for them.
end

local function current_screen()
    local ok, scr = pcall(function() return dfhack.gui.getDFViewscreen(true) end)
    if ok and scr ~= nil then
        return scr
    end
    local ok2, scr2 = pcall(function() return dfhack.gui.getCurViewscreen(true) end)
    if ok2 then
        return scr2
    end
    return nil
end

local function screen_type_name(scr)
    if scr == nil then
        return '<no viewscreen>'
    end
    local ok, value = pcall(function() return scr._type end)
    if not ok or value == nil or value == '' then
        return ABSENT
    end
    return tostring(value)
end

-- dfhack.gui.getFocusStrings(viewscreen) -> table of strings
-- (docs/dev/Lua API.rst:1137; library/LuaApi.cpp:1507).
local function focus_strings(scr)
    if scr == nil then
        return '<none>'
    end
    local ok, strings = pcall(function() return dfhack.gui.getFocusStrings(scr) end)
    if not ok or type(strings) ~= 'table' then
        return ABSENT
    end
    local parts = {}
    for _, item in ipairs(strings) do
        parts[#parts + 1] = tostring(item)
    end
    if #parts == 0 then
        return '<none>'
    end
    return table.concat(parts, ',')
end

local function log_transition(code)
    local event_name
    if code == EV_WORLD_LOADED then
        event_name = 'SC_WORLD_LOADED'
    elseif code == EV_MAP_LOADED then
        event_name = 'SC_MAP_LOADED'
    elseif code == EV_VIEWSCREEN_CHANGED then
        event_name = 'SC_VIEWSCREEN_CHANGED'
    else
        event_name = 'event=' .. tostring(code)
    end
    local scr = current_screen()
    emit(('[ai-embark-log] %s event=%s _type=%s focus=%s'):format(
        timestamp(), event_name, screen_type_name(scr), focus_strings(scr)))
    if code == EV_WORLD_LOADED or code == EV_MAP_LOADED then
        local ok, loaded = pcall(function() return dfhack.isMapLoaded() end)
        field('isMapLoaded', ok and fmt_value(loaded) or ABSENT)
    end
    log_screen_fields(scr)
end

local function on_state_change(code)
    local ok, err = pcall(log_transition, code)
    if not ok then
        emit('[ai-embark-log] handler error: ' .. tostring(err))
    end
end

-- Start / stop. Re-running while active toggles off, because the
-- harness drops trailing script arguments (see header). With a real
-- argument, `stop`/`disable` stops and `start`/`enable` starts.
local args = {...}
local first = args[1]

if _G._dfai_embark_log_active then
    dfhack.onStateChange[GLOBAL_KEY] = nil
    _G._dfai_embark_log_active = false
    emit('[ai-embark-log] stopped (toggled off; listener unregistered)')
    return
end

if first == 'stop' or first == 'disable' then
    print('[ai-embark-log] not running; nothing to stop')
    return
end

if first ~= nil and first ~= 'start' and first ~= 'enable' then
    qerror('usage: ai-embark-log [stop] -- run again to stop; ' ..
        'script arguments may be dropped by dfhack-run')
end

-- One fixed key: re-registering replaces the old handler instead of
-- adding a second one.
dfhack.onStateChange[GLOBAL_KEY] = on_state_change
_G._dfai_embark_log_active = true
emit('[ai-embark-log] started; logging to ' .. LOG_PATH ..
    ' (run again, or "ai-embark-log stop" in the console, to stop)')
-- Snapshot the screen that is already up, if logging starts mid-embark.
on_state_change(EV_VIEWSCREEN_CHANGED)
