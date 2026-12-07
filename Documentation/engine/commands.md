# Console commands

## Table

Each command is a static 32-byte record in `.data`: `{const char *name, 0, handler, 0}`. `tools/commands.py` lists all 129 of build 22373491 (`vendor/<build>/analysis/commands.tsv`: record RVA, handler RVA, name). Handlers of the ones we use go into [symbols.md](symbols.md).

How records are linked into the command system (static constructor, list head) is open; [M1 lot L5](../roadmap.md#m1-loader) needs it to add `bot`.

## Notable

| Command | Why |
|---|---|
| `addlocalplayer` | Adds a local player: the bot's way in |
| `testsplitscreen` | Starts a split-screen test game |
| `kexmultiplayer`, `map`, `spectate`, `suicide` | Game and match control |
| `debugai`, `debugainextpage` | Enemy AI state |
| `showregioninfo`, `showlinkedareanodes`, `debugrejecttable`, `showcollision` | Sectors, regions and links the pathfinder uses |
| `printnearbyactors`, `spawnactor` | Actor inspection |
| `giveweapons`, `givempweapons`, `giveammo`, `god`, `noclip`, `fly`, `warp` | Test setup |
| `listcmds`, `listvars`, `condump`, `kexlog`, `kexlog_channels` | Discover cvars and log channels at run time |
| `freezeobjects`, `gamespeed` | Slow down for observation |

Player actions such as attack and jump are not in this table: they are bindings (`bind`, `listbinds`).

## Cvars

Server cvars seen as strings: `sv_gamemode`, `sv_map`, `sv_maprotation`, `sv_maxplayers`, `sv_fraglimit`, `sv_timelimit`, `sv_pointlimit`, `sv_forcebalanceteams`, `sv_privacy`, `sv_filter`, `sv_rf_hydra`, `sv_rf_maxenemies`, `sv_rf_minperplayer`, `sv_pfm_maxoverlap`. Use `listvars` in game for the full set.
