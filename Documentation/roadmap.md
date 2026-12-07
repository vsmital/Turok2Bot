# Roadmap

Only the user accepts a milestone. A lot is done when its check has run, not when it compiles.

| Milestone | Scope | State |
|---|---|---|
| M0 | Reconnaissance, repository, tools, docs | Done ([report](implementation/reports/m0_recon.md)) |
| M1 | Loader: launcher, DLL injection, build check, hooks, our log and console command | Done, awaiting acceptance ([report](implementation/reports/m1_loader.md)) |
| M2 | One puppet bot: an extra local player driven by synthesized input, no viewport | Next |
| M3 | Navigation: routes from the engine's pathfinder, followed by inputs | In progress |
| M4 | Deathmatch brain: sight, aim, fire, weapon choice, items, respawn | |
| M5 | Other modes (TDM, Frag Tag, LMS, InstaRok, Raptor-Fest), map rotation, skill levels | |
| M6 | Hosting with bots in a private online lobby; package and release | |

## M1 loader

| Lot | Scope | Check |
|---|---|---|
| L1 | CMake/MSVC project: `turok2bot.dll`, `turok2bot-launch.exe` | Done |
| L2 | Launch path that survives the SteamStub | Done |
| L3 | Build check by SHA-256 of the image; refuse unknown builds | Known build accepted; refusal path untested |
| L4 | Vtable hook on `kexTurokGame::Tick` (inline hooks deferred until needed) | Done: every tic, map entry detected |
| L5 | Register a `bot` console command through the engine's command table | Done: typed in the console, output shown there |

## M2 puppet bot

| Lot | Scope | Check |
|---|---|---|
| P1 | Find where local player N's input is gathered each frame | `engine/input.md`, confirmed entries |
| P2 | `addlocalplayer` from our code in a local game (typed by hand it already joins a second player mid-match, no viewport) | Second player spawns a body |
| P3 | Synthesized input for that player (walk, turn, jump, fire) | Bot walks a circle and fires |
| P4 | Suppress its viewport and HUD | Host sees one full-screen view |
| P5 | Bot in a private online lobby: does a remote client see it? | Second machine or account sees it move |

State 2026-12-07: P2 done (join through `gameMode->vfunc[20]`), P3 walks, turns and fires (melee; jump not yet tried), P4 holds without extra work (no input-active flag, no view). Details in [players](engine/players.md#player-tick-host).

P5 decides the fallback: if extra local players cannot join hosted network games, bots must become fake network clients, a much larger job.

## M3 navigation

| Lot | Scope | Check |
|---|---|---|
| N1 | Map the pathfinder: entry point, state, region and link layout | `engine/ai.md`, entries with evidence |
| N2 | Region lookup for a position; `bot route` prints the route from the bot to the host | Route listed in the console, regions match `showregioninfo` |
| N3 | Steer: turn toward the next route point and walk; re-route on arrival or when stuck | Bot reaches the host from across the map |
| N4 | Roam: pick goals (spawn points, items) and keep moving | Bot roams a map for 5 minutes without sticking |
| N5 | Jumps, ladders, water and hazards along links | Roams the 15 MP maps; stuck count per map |

State 2026-12-07: N1 done ([ai](engine/ai.md)); N2 `bot route` works (not yet compared with `showregioninfo`); N3 follows the host across one map. N4 roams region centroids: in 5 minutes on N64 Endangered Species, 23 goals reached, 4 dropped, 62 000 units travelled, never stuck for good (jump at 2 s, strafe at 4 s, drop the goal at 6 s or after 30 s). Every dropped goal lay on one raised ledge (z 306 near 137..342, -1007..-836): the bot circles below it near (860 -1200 0), so its route needs a lift or a jump up (N5). N5: the search climbs Wall regions (routes up cliffs); routes rising across walls are now refused unless a wall is Climb or Ladder, which took 5-minute stuck time from 32 s to 2 s on this map ([ai](engine/ai.md#runs-2026-12-07-n5)). Lifts (`kexPlatformComponent`) are mapped; across all 15 MP maps only City-5 has one, and it does not travel. A 3-minute roam on every map ([ai](engine/ai.md#runs-2026-12-07-all-mp-maps)) found goals on Wall regions (fixed: roam goals skip walls), no route out of Harbor-9's spawn room, and a launcher on Mosh Crypt the bot cannot finish. `FindPath` stops after 200 regions, so bots now plan whole routes themselves (A* over the region graph with step, jump and climb rules, learned teleporters; [ai](engine/ai.md#runs-2026-12-07-own-planner)): on Harbor-9 the bot leaves the spawn room up its ladder and reaches 2051 of 2291 regions. Bots avoid Damage regions and the regions where one of them died. With the planner on all 15 maps ([ai](engine/ai.md#runs-2026-12-07-planner-on-all-mp-maps)), 12 maps run with under 10 s stuck in 3 minutes; open are swimming (City-4: 91 s motionless in a pool), one-way drops into areas the planner cannot leave (H2 Whoa!, Escheria, Lair of Oblivion, where part of it is a step test that reads a drop as too high), a ladder on Moonlit Mayhem, and routes longer than the 30 s goal timeout on the large maps.
