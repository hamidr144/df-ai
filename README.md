Watch Dwarf Fortress play itself!

Plugin for DFHack.

**[Download a pre-built version from the releases page.](https://github.com/BenLubar/df-ai/releases)**

*Want the latest (probably broken) changes? Download the latest version of df-ai compiled for the current DFHack version from [BuildMaster](https://buildmaster.lubar.me/applications/2/overview).*

Run `enable df-ai` in the dfhack console to start. Run `help ai` for a list of [console commands](https://github.com/BenLubar/df-ai/wiki/Console-Commands).

Does not handle already started forts, but can resume from df-ai saves and handle fresh embarks. Check `dfhack-config/df-ai.json` for settings.

## Pause and camera

`ai unpause` (only while df-ai is enabled) clears pending announcements and unpauses with `World::SetPauseState(false)`, without feeding keys. It prints `df-ai: unpaused, paused=no` and succeeds only when the game is actually unpaused afterwards. If a UI screen still holds the pause, the command fails; the state APIs used here cannot close UI screens. When `allow_pause` is false in `dfhack-config/df-ai.json`, df-ai also unpauses automatically when the game pauses. The default is `allow_pause` true.

`camera` defaults to false in `dfhack-config/df-ai.json`. When it is true, df-ai centres the dwarfmode view on `plotinfo->follow_unit` / `follow_item` with `Gui::setViewCoords`, throttled. It follows the target set by the player or another DFHack tool and does not choose follow targets itself. Stale, removed, killed, or invalid-position targets are cleared instead of being centred on. When `camera` is false, the camera code is inert and `ai` status reports `camera disabled`. When it is true, `ai` status includes the view coordinates and the follow target.

[![xkcd 1223](https://imgs.xkcd.com/comics/dwarf_fortress.png "I may be the kind of person who wastes a year implementing a Turing-complete computer in Dwarf Fortress, but that makes you the kind of person who wastes ten more getting that computer to run Minecraft.")](https://xkcd.com/1223/)

See the [df-ai wiki](https://github.com/BenLubar/df-ai/wiki) for more information.
