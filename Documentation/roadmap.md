# Roadmap

Only the user accepts a milestone. A lot is done when its check has run, not when it compiles.

| Milestone | Scope | State |
|---|---|---|
| M0 | Reconnaissance, repository, tools, docs | Done ([report](implementation/reports/m0_recon.md)) |
| M1 | Loader: launcher, DLL injection, build check, hooks, our log and console command | Done, awaiting acceptance ([report](implementation/reports/m1_loader.md)) |
| M2 | One puppet bot: an extra local player driven by synthesized input, no viewport | P2-P4 work; P5 parked until a second machine or Steam account is available |
| M3 | Navigation: routes from the engine's pathfinder, followed by inputs | N5 parked with open items |
| M4 | Deathmatch brain: sight, aim, fire, weapon choice, items, respawn | D1-D5 work, awaiting acceptance |
| M5 | Other modes (TDM, Frag Tag, LMS, InstaRok, Raptor-Fest, Rok Mix), map rotation, skill levels | All six modes work (TDM, LMS, Frag Tag, InstaRok, Raptor-Fest, Rok Mix), awaiting acceptance |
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

P5 (2026-12-08): hosting a LAN game alone, a bot added mid-match never becomes a player (the LAN driver fires no join event), and static reading shows remote clients are never sent the player-joined message for host-local players, while the per-tic snapshot may still carry its puppet ([players](engine/players.md#split-screen-players-in-network-games)). Online (PlayFab) adds need an authenticated PlayFab user per slot. Bots now join LAN games: the host fires the lobby join the LAN driver skips, spawns the bot and sends clients the player-joined message; 3 bots played 3 minutes in a solo LAN game. Each network bot takes the first free player id, so remote joiners keep theirs. Parked until a second machine or Steam account is available; open: what a client sees (scoreboard, kill feed, movement, a client joining after the bots), PlayFab lobbies.

P5 decides the fallback: if extra local players cannot join hosted network games, bots must become fake network clients, a much larger job.

## M3 navigation

| Lot | Scope | Check |
|---|---|---|
| N1 | Map the pathfinder: entry point, state, region and link layout | `engine/ai.md`, entries with evidence |
| N2 | Region lookup for a position; `bot route` prints the route from the bot to the host | Route listed in the console, regions match `showregioninfo` |
| N3 | Steer: turn toward the next route point and walk; re-route on arrival or when stuck | Bot reaches the host from across the map |
| N4 | Roam: pick goals (spawn points, items) and keep moving | Bot roams a map for 5 minutes without sticking |
| N5 | Jumps, ladders, water and hazards along links | Roams the 15 MP maps; stuck count per map |

State 2026-12-07: N1 done ([ai](engine/ai.md)); N2 `bot route` works, and its host region matched the engine's own (the player's world component `+0x68`) at 5 positions on N64 Endangered Species (2026-12-08); N3 follows the host across one map. N4 roams region centroids: in 5 minutes on N64 Endangered Species, 23 goals reached, 4 dropped, 62 000 units travelled, never stuck for good (jump at 2 s, strafe at 4 s, drop the goal at 6 s or after 30 s). Every dropped goal lay on one raised ledge (z 306 near 137..342, -1007..-836): the bot circles below it near (860 -1200 0), so its route needs a lift or a jump up (N5). N5: the search climbs Wall regions (routes up cliffs); routes rising across walls are now refused unless a wall is Climb or Ladder, which took 5-minute stuck time from 32 s to 2 s on this map ([ai](engine/ai.md#runs-2026-12-07-n5)). Lifts (`kexPlatformComponent`) are mapped; across all 15 MP maps only City-5 has one, and it does not travel. A 3-minute roam on every map ([ai](engine/ai.md#runs-2026-12-07-all-mp-maps)) found goals on Wall regions (fixed: roam goals skip walls), no route out of Harbor-9's spawn room, and a launcher on Mosh Crypt the bot cannot finish. `FindPath` stops after 200 regions, so bots now plan whole routes themselves (A* over the region graph with step, jump and climb rules, learned teleporters; [ai](engine/ai.md#runs-2026-12-07-own-planner)): on Harbor-9 the bot leaves the spawn room up its ladder and reaches 2051 of 2291 regions. Bots avoid Damage regions and the regions where one of them died. With the planner on all 15 maps ([ai](engine/ai.md#runs-2026-12-07-planner-on-all-mp-maps)), 12 maps run with under 10 s stuck in 3 minutes; swimming works since 2026-12-08 (City-4 pool left in 4-6 s; the step test's edge numbering, fixed then, had shut City-4's start area in and kept most of Lair out; [ai](engine/ai.md#runs-2026-12-08-swimming)), and so does climbing (Moonlit Mayhem's ladder, climb walls on Lair and City-4); one-way drops are avoided since 2026-12-08: routes keep to the main area the planner finds with teleporters and jump pads read from the region sets (Escheria 25 goals in 3 minutes, none dropped; [ai](engine/ai.md#runs-2026-12-08-swimming)); goals are dropped when their route stops shrinking for 15 s, not after a fixed 30 s, so long routes finish; bots aim at the edge into the next region rather than its centroid and stop short of drops off their route, which opened City-4's rooftops; teleporters work both ways (Lair's pads, each sending to the other, shuttled in 0.3-1.7 s); open are bots dropping off H2 Whoa!'s walkways (2 in 3 minutes with 3 bots), and props the region data does not show (a side-step on a mesh trace did not help).

## M4 deathmatch brain

| Lot | Scope | Check |
|---|---|---|
| D1 | Enemies: other players present, in game and alive; line of sight through an engine trace | Log lists each visible enemy per second; walls hide them |
| D2 | Aim and fire: turn and pitch toward a visible enemy, fire when on target | Two bots damage each other; frags counted |
| D3 | Respawn and fight-or-roam: chase an enemy last seen, roam otherwise | 5-minute bot match: frags on both sides, no idle bot |
| D4 | Weapon choice: switch to the best owned weapon with ammo for the range | Bots use more than their starting weapon |
| D5 | Items: route to weapons, ammo and health by need | Bots pick up items; fewer empty-weapon tics |
| D6 | Skill levels 1-5 (reaction, aim error, turn rate, fire cone, field of view, leading, strafing, detours), each value tunable per bot in `%LOCALAPPDATA%\turok2bot\turok2bot.ini` | Skill 1 bots lose clearly to skill 5 bots; an ini change takes effect at the next bot add or `bot reload` |
| D7 | Combat movement: strafe side to side, hold a fighting distance, never step off a ledge or into a hazard | Bots strafe in fights; no more falls than without it |

State 2026-12-07: D1-D3 work (`src/dll/fight.c`). Each bot scans the other players every 6 tics and takes the nearest one `HitScan` shows from its eye ([ai](engine/ai.md#line-of-sight-hitscan)), turns and pitches toward its chest while keeping its route's move direction (it strafes), and fires 10-tic bursts when within 0.15 rad. An enemy that drops out of sight becomes a goal at its last-seen point; a death in a fight no longer marks route regions deadly. 3 bots on N64 Endangered Species for 3 minutes: 14, 17 and 13 kills, 12, 9 and 9 deaths, 5-8 chases each, 2-5 s stuck. D4: twice a second a bot switches, through `SelectWeapon`, to the first owned weapon with ammo from a near (< 350) or far priority list (splash weapons only at range, Nuke and PFM never). A route region is marked deadly only when the bot died off its route, so deaths to unseen enemies no longer close floor regions. 3 bots for 5 minutes: 24, 14 and 19 kills, 13, 19 and 17 deaths, 16 switches, 8 weapons fired; bot 1 reached the frag limit at 4:35, the match moved on to H2 Whoa! and the bots played on. Bots do not lead moving targets.

D5: twice a second the object list is scanned for weapon, ammo, health and life-force pickups that are not removed ([items](engine/items.md)); a bot needing a goal takes the one worth most per distance (health by how hurt it is, unowned weapons by rank, ammo for an owned weapon it is short of) before roaming, and skips for 10 s an item it reached or could not route to. 3 bots for 3 minutes on N64 Endangered Species: 34 item goals reached, 15, 19 and 11 kills, 10, 10 and 13 deaths, 2-5 s stuck; the Plasma Rifle became the second most-fired weapon after the starting crossbow. Items are only picked when a goal is chosen: a bot hurt on its way to a roam goal does not turn back for health.

After D5: a roaming bot re-checks pickups every 2 s and turns aside for one worth 100 or more (health when below 50, a top weapon it lacks): in 3 minutes bots at 10-25 health detoured to health 1-6 times each. Bots lead targets by projectile flight time ([projectiles](engine/projectiles.md); target velocity smoothed over ~10 tics, gravity drop for grenades and bows). Three 3-minute runs with 3 bots (`T2B_NOLEAD=1` turns leading off): damage within 1 s of a burst per burst 7.4 and 6.8 with leading, 6.6 without; total damage 3884 and 3737 against 4772, kills 48, 47, 48. Most projectiles fly 12 000-41 000 units/s, so a target moves about a body width during the flight at 1000 units: no measurable gain, kept for the slow weapons (grenades, rockets, Plasma_MP).

D6-D7 (`src/dll/skill.c`, [getting started](getting_started.md#bots)): five skill levels set reaction time, a wandering aim error, turn rate, fire cone, field of view for noticing new enemies, leading, strafing and detours; every value can be overridden per level in the ini, and each bot slot can have its own level. In a fight a bot strafes across the enemy's line, switching side every 0.4-1.2 s, backs off under 250 and adds the strafe to its route beyond 700; a step is taken only into its own or a walkable neighbouring region (two steps at most) with no hazard, no learned death spot and no drop over 48, else the other side, else steering's move. Fighting no longer counts as stuck. 5 minutes, one bot each at levels 1, 5 and 3: 11, 23 and 16 kills, 20, 5 and 10 deaths. N64 Vulcan's Forge, 3 bots at level 4 for 3 minutes, strafing on/off: 10/9 deaths, 5/3 of them in Damage regions, 3/4 in fights; both runs show the same Vulcan navigation traps (bots left with 8 and 24 reachable regions), so strafing adds no measurable falls.

## M5 other modes

State 2026-12-08: Team Rok Match (TDM). The engine puts each bot joining mid-match on the smaller team and blocks damage between teammates, so bots only had to stop targeting their own team (`t2b_teammates`, [players](engine/players.md#teams)). 3 bots for 3 minutes on N64 Endangered Species: before the change they fired at teammates without effect; after it, every bot fought only the other team. Bots do not yet play for the team (no grouping, no score awareness). Last Turok Standing (LMS) is round-based with one life per round; bots join, get eliminated and come back with the next round as players do ([players](engine/players.md#last-man-standing)). The level holds no pickups, so a bot without a goal heads for the nearest living enemy, re-aimed every second; a new round moves everyone to a spawn point, which bots had learned as teleporters and then waited on, so goals and teleporter learning reset at each round change. 3 bots for 6 minutes on N64 Endangered Species: rounds took 57, 23 and 156 s with roaming only, 24-46 s with hunting and the reset; a full match (3 round wins) ended and the next map started with the bots; stuck 1-18 s per bot (13-41 s before). Frag Tag: one player is the monkey and scores by touching the talisman; the others score only by killing the monkey ([players](engine/players.md#frag-tag)). Bots playing it as deathmatch fought everyone; now the monkey bot heads for the talisman and skips pickups and chases, the others target and hunt only the monkey, and goals and teleporter learning reset whenever the monkey changes (both players respawn). 3 bots for 5 minutes on N64 Endangered Species: monkey bots scored at the talisman 4-26 s after becoming the monkey, the hunters fired only at the monkey, bot scores 8, 9 and 13. InstaRok: one Plasma Rifle with infinite ammo, health 1, no pickups ([players](engine/players.md#instarok)); bots needed no change: with no pickups they hunt, and they only ever switch to owned weapons. 3 bots on N64 Endangered Species reached the 20-frag limit in under 3 minutes (57 deaths), and the next map started with the bots. The rifle cannot fire underwater; bots do not avoid water. Raptor-Fest (`kexGameModeSurvival`): all players on one team against monsters that spawn ever faster; one life each once the first monster spawned; the highest kill count wins when everyone is dead ([players](engine/players.md#raptor-fest)). Bots only ever targeted players, so they never fired. Now every tic the object list is filtered for living monsters, which bots target and hunt like players (aimed at the middle of their box, no leading). 3 bots on N64 Endangered Species: before, 0 kills and the team dead within about 2 minutes; after, 25, 26 and 37 kills and the last bot alive about 3 minutes after the first monster. Rok Mix (`kexGameModeRNG`): deathmatch where each spawn adds one random weapon with full ammo, and generators make no weapon pickups ([players](engine/players.md#rok-mix)); bots needed no change: the mode selects the weapon once and never forces it, and bots switch among owned weapons. 3 bots on N64 Endangered Species, 2 minutes: 17 different weapons fired, scores 6, 8 and 8. Bots never pick PFM or Nuke (left out of the weapon lists on purpose).
