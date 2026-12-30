Watch Dwarf Fortress play itself!

Plugin for DFHack.

**[Download a pre-built version from the releases page.](https://github.com/BenLubar/df-ai/releases)**

*Want the latest (probably broken) changes? Download the latest version of df-ai compiled for the current DFHack version from [BuildMaster](https://buildmaster.lubar.me/applications/2/overview).*

Run `enable df-ai` in the dfhack console to start. Run `help ai` for a list of [console commands](https://github.com/BenLubar/df-ai/wiki/Console-Commands).

Automatic embark has been removed. df-ai can resume from df-ai saves, but does not handle already started forts. Check `dfhack-config/df-ai.json` for settings.

## Logging

`write_console` and `write_log` default to true in `dfhack-config/df-ai.json`. `AI::debug` writes normal messages to the console when `write_console` is true and appends timestamped messages to `df-ai.log` when `write_log` is true. When `write_log` is true, `df-ai.log` open and write failures are reported through the console only when `write_console` is true. Setting `write_log` to false disables writes to `df-ai.log`. `df-ai-debug.log` is a separate file for debug and assertion messages.

## Pause and camera

`ai unpause` (only while df-ai is enabled) clears pending announcements and unpauses with `World::SetPauseState(false)`, without feeding keys. It prints `df-ai: unpaused, paused=no` and succeeds only when the game is actually unpaused afterwards. If a UI screen still holds the pause, the command fails; the state APIs used here cannot close UI screens. When `allow_pause` is false in `dfhack-config/df-ai.json`, df-ai also unpauses automatically when the game pauses. The default is `allow_pause` true.

`camera` defaults to false in `dfhack-config/df-ai.json`. When it is true, df-ai centres the dwarfmode view on `plotinfo->follow_unit` / `follow_item` with `Gui::setViewCoords`, throttled. It follows the target set by the player or another DFHack tool and does not choose follow targets itself. Stale, removed, killed, or invalid-position targets are cleared instead of being centred on. When `camera` is false, the camera code is inert and `ai` status reports `camera disabled`. When it is true, `ai` status includes the view coordinates and the follow target.

## Military

`military` defaults to false in `dfhack-config/df-ai.json`. When it is true, df-ai creates the first squad with `Military::makeSquad` when none exists and tops up the first existing squad otherwise, filling free positions with `Military::addToSquad`. Position 0, the commander slot, is left for the game. Eligible dwarves are adult, alive and sane citizens who are not already in a squad, hold no noble position, and do not have HUNT enabled. A dug, fully built barracks is assigned with `Military::updateRoomAssignments` when one is ready; squad creation and filling do not wait for a barracks. Kill-list orders are added and cancelled by editing `squad_order_kill_listst` state directly, so no military-layer screens or key feeds are used.

Enemy tagging inspects active, alive, non-own-civ units at a valid, non-hidden position that are not in a container. Megabeasts, semi-megabeasts, forgotten beasts, titans, demons and night creatures get orders from all squads. Undead, active invaders, marauders, underworld creatures, uninvited visitors, and roaming wilderness creatures attacking a citizen get an order from the first fortress squad with an occupied position that is not already targeting the unit. Orders are cancelled for hunting targets and for units no longer active on the map.

Drafted dwarves have MINE, CUTWOOD and HUNT cleared, and squad members are exempt from the usual MINE/CUTWOOD re-granting for citizens. df-ai no longer confiscates weapons for labour needs, dismisses soldiers for noble duties, drafts resident mercenaries, or enforces min/max military percentages.

## Trade

`trade` defaults to false in `dfhack-config/df-ai.json`. When it is true, a throttled pass, running after the military pass every 100th update, looks for a caravan in `AtDepot` state in `plotinfo->caravans`. Caravans still approaching are waited on and never marked; with no caravan at the depot or no fully built depot, the pass does nothing. Depot construction stays plan-driven through `generic01_depot`; df-ai only acts on a fully built depot.

At a fully built depot, df-ai requests a broker by writing the depot's `trade_flags` `trader_requested` flag directly, since no DFHack wrapper exists for that write. Only a broker is requested; `anyone_can_trade` is left alone. The broker is then discovered read-only from the fortress `TRADE` position holder and checked for a `TradeAtDepot` job, since df-ai does not appoint position holders and no DFHack API exists for that. Marking waits until the broker is on that job.

Goods are marked with `Items::markForTrade` when `Items::canTrade` accepts them and `Stocks::willing_to_trade_item` accepts them, with container contents respected; items already in a job are skipped. DFHack 53 has no direct negotiation API, so df-ai does not negotiate: the player still drives the trade screen and the goods exchange. The want-side predicates `want_trader_item` and `want_trader_item_more` are retained for a future negotiation port and are currently unused.

[![xkcd 1223](https://imgs.xkcd.com/comics/dwarf_fortress.png "I may be the kind of person who wastes a year implementing a Turing-complete computer in Dwarf Fortress, but that makes you the kind of person who wastes ten more getting that computer to run Minecraft.")](https://xkcd.com/1223/)

See the [df-ai wiki](https://github.com/BenLubar/df-ai/wiki) for more information.
