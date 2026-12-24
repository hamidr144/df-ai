# df-ai tests

## `test/main.lua` — DFHack `ai validate` test

Runs `dfhack.run_command('ai', 'validate')` and writes the result to
`test_status.json` (relative to the current working directory), preserving
the original single-key format:

- `{"ai":"passed"}` when `dfhack.run_command('ai', 'validate')` returns
  `CR_OK`.
- `{"ai":"failed"}` for any other status.

On failure, after `test_status.json` has been written and the optional
`done_command` argument has been run, the script raises a Lua `error()` so
the harness can observe the failure. It does not use `os.exit()`, which
would terminate Dwarf Fortress itself.

## AJV schema checks (not run from Lua)

These commands are copied verbatim from the `install:` and `script:` sections
of `.travis.yml` at the repository root. Run them from the repository root
(the paths below are relative). No pinned AJV CLI version is stated in the
repo: `.travis.yml` installs with an unpinned `npm install ajv-cli`.

```sh
npm install ajv-cli
node_modules/.bin/ajv compile -s "schemas/*.json" -r "schemas/*.json"
node_modules/.bin/ajv test --valid --errors=text --error-data-path=property --all-errors -s schemas/plan.json -r "schemas/*.json" -d "plans/*.json" > /dev/null
node_modules/.bin/ajv test --valid --errors=text --error-data-path=property --all-errors -s schemas/room-instance.json -r "schemas/*.json" -d "rooms/instances/*/*.json" > /dev/null
node_modules/.bin/ajv test --valid --errors=text --error-data-path=property --all-errors -s schemas/room-template.json -r "schemas/*.json" -d "rooms/templates/*/*.json" > /dev/null
```

Coverage:

- `ajv compile` — all schemas in `schemas/`.
- `schemas/plan.json` — all `plans/*.json`.
- `schemas/room-instance.json` — all `rooms/instances/*/*.json`.
- `schemas/room-template.json` — all `rooms/templates/*/*.json`.
