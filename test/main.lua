local args = {...}
local done_command = args[1]

print('Running tests')

local status = dfhack.run_command('ai', 'validate')
local result = 'passed'
if status == CR_OK then
    print('test passed: df-ai:validate')
else
    result = 'failed'
    dfhack.printerr('test errored: df-ai:validate: status=' .. tostring(status))
end

local f = io.open('test_status.json', 'w')
f:write('{"ai":"' .. result .. '"}')
f:close()
if done_command then
    dfhack.run_command(done_command)
end
if result ~= 'passed' then
    -- Signal failure to the harness after the status file has been
    -- written and any done_command has run, so teardown still happens.
    -- Raising a Lua error is the failure signal available to a DFHack
    -- script; do not use os.exit(), which would terminate DF itself.
    error('test failed: df-ai:validate: status=' .. tostring(status))
end
