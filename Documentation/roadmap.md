# Roadmap

Only the user accepts a milestone. A lot is done when its check has run, not when it compiles.

| Milestone | Scope | State |
|---|---|---|
| M0 | Reconnaissance, repository, tools, docs | Done ([report](implementation/reports/m0_recon.md)) |
| M1 | Loader: launcher, DLL injection, build check, hooks, our log and console command | Done, awaiting acceptance ([report](implementation/reports/m1_loader.md)) |
| M2 | One puppet bot: an extra local player driven by synthesized input, no viewport | Next |
| M3 | Navigation: routes from the engine's pathfinder, followed by inputs | |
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
