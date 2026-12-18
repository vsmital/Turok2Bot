# Players

Build 22373491. How players are stored, how a local player joins a match, and what decides the split-screen views. All entries `candidate` (Ghidra and capstone reads, no run yet). `game` is `g_game` (`kexTurokGame`, `.data` `0xba3ae0`); `slot N` is its vtable slot (`0x89c7f8 + 8N`).

## Player table

`kexPlayer` (no RTTI) is an array of `MAX_PLAYERS` = 16 structs embedded in `game`, stride `0x3a8`, at `game+0x14228` (`.data` `0xbb7d08`). Player id = array index. Local players map to ids through per-localnum arrays, `MAX_LOCALPLAYERS` = 8.

| Where | Type | Meaning | Evidence |
|---|---|---|---|
| `game+0x14228 + id*0x3a8` | `kexPlayer[16]` | all players, local and remote | `GetPlayer` slot 52 `0x246af0` returns it; asserts `id >= 0 && id < MAX_PLAYERS` (`id > 0xf`) |
| `game+0x17ca8 + localnum` | `uint8[8]` | `m_clientPlayerID[localnum]` (player id of a local view) | assert string in `0x246590`; set by slot 38 `0x2460b0` |
| `game+0x141e8 + localnum*8` | `kexPlayer *[8]` | cached `&players[m_clientPlayerID[localnum]]` | written only by slot 38 and `Init` (`0x24363e`) |
| `game+0x17cb0 + localnum` | `uint8[8]` | second id per localnum (same value in both callers; meaning open) | slot 39 `0x2461b0` |
| `game+0x17cb8 + localnum` | `uint8[8]` | local view active | slot 40 `0x2462a0` sets, slot 41 `0x246330` reads |
| `game+0x14138` (`.data` `0xbb7c18`) | `kexGameMode *` | current game mode | `kexPlayLoop::Start` calls `[*0xbb7c18]+0x70/+0xa8` per id |

Accessors (all `__fastcall(game, ...)`): slot 38 `SetClientPlayerID(localnum, id)`, 39 `0x2461b0 (localnum, id)`, 40 `SetLocalActive(localnum, bool)`, 41 `IsLocalActive(localnum)`, 42 `0x246870` count of local views (active and puppet non-null), 44 `0x246a90 LocalNumOfPlayer(kexPlayer*)` (-1 if not local), 45 `0x2463c0 SetupLocalPlayers(count)`, 47 `0x246590 LocalPlayer(localnum)` -> `kexPlayer*`, 48 `0x246680 ClientPlayerID(localnum)`, 49 `0x246770 IsLocalPlayer(kexPlayer*)`, 50 `0x2467d0 IsLocalPuppet(actor)`, 51 `0x246830 IsLocalPlayerID(id)`, 52 `0x246af0 GetPlayer(id)`, 53 `0x246b80 SetPlayerActiveInGame(id)` (string `kexTurokGame::SetPlayerActiveInGame`).

Iterate all players: `for id in 0..15: p = game+0x14228+id*0x3a8`, present when `p+0x3a2 != 0`. Local views: `for localnum in 0..7 if game[0x17cb8+localnum]: p = GetPlayer(game[0x17ca8+localnum])`. The script global `kPlayer LocalPlayer` is bound to `LocalPlayer(0)` at registration (`0x294bcf`).

## kexPlayer fields

| Off | Type | Meaning | Evidence |
|---|---|---|---|
| `+0x110` | int | state: 0 absent, 1 set up as local / joined, 2 after spawn with `+0x3a1`, 3 in game | `SetupLocalPlayers` writes 1; `SetPlayerActiveInGame` and DM `0x335310` write 3; DM `PlayerBeginLevel` `0x32d0e0` writes 0/2/3 |
| `+0x118` | `kexPuppet *` | `m_pActor` | script `kPlayer::Actor` `0x200260`; assert `m_pActor` in `player.cpp`; `0x389490` attaches a puppet |
| `+0x120` | int | player id | `PlayerNumber` `0x23fdb0` |
| `+0x128` | `kexStr` | name (`playername` lobby key) | `PlayerName` `0x378ac0`; `0x268630` copies `playername` |
| `+0x150` | `kexStr` | skin | `PlayerSkin` `0x23fdc0` |
| `+0x190` | int | team: -1 none, 0 red, 1 blue ([Teams](#teams)) | `Team` `0x20e330`; enum strings `0x37d8f0`; written only by `SetTeam` `0x378ad0` and the init `0x3781c0` (-1) |
| `+0x1d9` | bool | `g_autoswitchnewweapon` | `0x268630`, `0x251ed0` |
| `+0x200` | `kexRenderView *` | this player's view; `== g_pRenderView[id]` (`.data` `0xbc6df0`, 16 pointers); view `+0x60` camera origin | `kexPlayLoop::Draw` `0x280c40`; `0x249660` reads `+0x60..0x68` |
| `+0x230..+0x23c` | int x4 | viewport x, y, w, h | `0x37aec0` writes them |
| `+0x280` | `kexSharedPtr<lobbyPlayer_s>` | lobby entry; lobby entry `+0x48` points back here | `0x268630`, `0x26e650` |
| `+0x3a1` | bool | spawn-pending flag read by `PlayerBeginLevel` (meaning open) | `0x32d0e0` |
| `+0x3a2` | bool | present in the match | set by join `0x268630`/`0x26e650`, cleared by leave `0x268f50` |

Score, frags, deaths: frags `+0x390`, deaths `+0x394` in TDM ([Teams](#teams)). `SetPlayerActiveInGame` zeroes `+0x1b4` (= -1), `+0x1bc`, `+0x1e4..+0x1fb`, `+0x208` (likely per-life stats); the scoreboard `0x261c50` reads frags/deaths from its own 0x30-byte rows (`+0xc`, `+0x10`).

## kexPuppet / kexActor fields

From the script registrations in `0x294460` (method pointer is the `lea rdx` before each declaration):

| Off | Type | Meaning | Getter |
|---|---|---|---|
| `+0x20` | `kVec3` | origin | `Origin` `0xfb700` |
| `+0x38` | `kAngle` (float) | yaw | `Yaw` `0xfd390` |
| `+0x3c` | `kAngle` (float) | pitch | `Pitch` `0x293690` |
| `+0x70` | float | health | `Health` `0x1ff010` |
| `+0x84` | uint32 | actor flags; `0x8000` tested by `kexPlayLoop::Start` before re-spawning | `Flags` `0x1ff020` |
| `+0x188` | `kexWorldComponent *` | collision; `+0x68` region pointer (`(r - *0xb14608)/0x188` = region index) | `WorldComponent` `0x1feff0`; `0x246b80` |
| `+0x190` | `kexMovementComponent *` | movement; velocity `kVec3` at component `+0x84` | `MovementComponent` `0x215f70`, `Velocity` `0x1ff020` |
| `+0x228` | `kexPlayer *` | owner | `0x389490` writes it |
| `+0x230` | uint | player flags | `kPuppet::PlayerFlags` `0x252960` |

## Joining

- Match start (lobby state 2): `kexTurokGame::Start` registers lambda_1 (`0x2522a0` -> `0x244450`) on lobby-state changes. State 2 calls `SetupLocalPlayers(driver->vfunc[2]())` (local lobby: `0xfc350`, local player count `driver+0x2c`), sets each local lobby player's `InGame` = 1, then `NewMultiplayerGame` (slot 67, `0x24d840`). `SetupLocalPlayers(n)` clears players 1-15, then for `localnum < n`: active = 1, `m_clientPlayerID[localnum] = localnum`, state 1. Every other caller passes 1 (new game, load, `map`); `testsplitscreen N` passes N.
- `addlocalplayer` -> `AddLocalPlayer` `0xa3ef0` -> `localLobbyDriver` vtable `0x84ebb0` slot 1 `0xfba10`: appends a `lobbyPlayer_s` (`+0x40` localnum, `+0x44` is-local), sets `playername`, `IsSplitscreen` for localnum > 0, and, when `mgr+0x4c == 2` (in game), fires lobby-player event 0 through the listener map `0xa26c0`.
- A local slot's name comes from the sign-in service (`user_svc` `0xb55000`) vtable slot 9 (`+0x48`, `kexStr *(svc, kexStr *out, int localnum)`), which `0xfba10` stores as `playername`: Steam (`kexSocialSignInSteam` vtable `0x8902a8`, `0x1c1100`) returns the persona name and, for localnum > 0, `"{} ({})"` with the localnum; PlayFab (`0x891308`, `0x1d94a0`) returns `Player ({})` for a slot without a profile. `0x29460` assigns a C string to a `kexStr`. Rewriting the result for bot slots names them in the chat line, kill feed and scoreboard (run 2026-12-08).
- Closing a local server signs the extra local slots out: the next match starts with the host alone (`bot status`, run 2026-12-08).
- `kexTurokGame::Start` lambda_2 (`0x89c550`, call `0x252060`): event 0 -> `OnLobbyPlayerJoined` `0x268630`, 1 -> leave `0x268f50`, 2 on a local entry -> quit to title. The chat line `{} connected` comes from the UI listener `0x2c7f80` (`chat_joined`).
- `OnLobbyPlayerJoined` on the host or offline (`driver->vfunc[6]`, local driver `0x56c50` returns 1): a **local** entry takes `players[localnum]` (id = localnum), sets `+0x3a2`, name, skin, `+0x1d9`, and returns. It does not set the local-active flag, does not call `SetupLocalPlayers`, and does not call the game mode. A **remote** entry (with `InGame` = "1") takes the first free id, then calls `gameMode->vfunc[20]` (`+0xa0`, DM `0x32d0b0`: state 3, spawn via `0x32d800`), so it spawns at once.
- `kexPlayLoop::Start` `0x280500` calls, for each of the 16 ids, `gameMode->vfunc[14]` (`+0x70`, DM `FindPlayerStart` `0x32c480`: spawns a puppet, class 20000, at a player start, attaches it with `0x389490`) when the player has no puppet, then `vfunc[21]` (`+0xa8`, DM `0x32d0e0` `PlayerBeginLevel`: absent -> state 0; present -> spawn, state 2 or 3). So every id has a puppet from level start, absent ones in state 0 with health 0 (run 2026-12-07).
- Hence a local player added mid-match has a puppet but stays in state 0 until the next level start. Calling `gameMode->vfunc[20]` for its id puts it in state 3 at a player start with health 100 (run 2026-12-07, Rok Match, local lobby).

## Player tick (host)

- The game mode's per-tic player loop `0x3343a0` walks ids 0-15. On a host (lobby driver active, `mgr+0x4c` not 0 or 3, driver `vfunc[6]` true) it asks `kexTurokGame` vtable `+0x198` (`IsLocalPlayerID(id)` `0x246830`: some localnum with the input-active flag maps to `id`). True: the puppet ticks once (`0x387310`) on the `kexPlayer`'s own command. False: it ticks once per network command queued at `kexPlayer+0x240` (count `+0x24c`, at most 4 or 15 per tic, popped by `0x37c7f0`/`0x37d3c0`).
- A local player without the input-active flag is therefore treated as remote and never ticks. Returning true from `+0x198` for its id makes it tick on the command written into the `kexPlayer`, with no viewport (run 2026-12-07). Other callers of `+0x198`: team change `0x348660`, kick menu `0x34ae50`.

## Weapons (`kexPlayer`)

Read by the fire handler `0x37a930` (buttons bit 0 fire, bit 7 alt-fire):

| Off | Type | Meaning | Status |
|---|---|---|---|
| `+0x198` | ptr | weapon entries, stride 0x20: `+0` weapon object, `+0x10`/`+0x18` ammo pointers (`int` count at `+0`; null for melee) | candidate |
| entry `+0x8` | u8 | owned; `weapon`/`weaponslot`/`weapnext` skip an entry without it | candidate |
| ammo `+0x0` / `+0x4` / `+0x8` | int / float / ptr | count; recharge timer (fire handler subtracts 1/60 per tic); ammo def, whose `+0x40` u8 is `bRecharge` (`0x247175`). Usable: pointer null, or `bRecharge`, or count > 0 (`0x2595a0`) | candidate |
| `+0x1b4` | int | pending weapon index (-1 none); fire handler `0x37a930` makes it current once the weapon is not in state 4 | candidate |
| `+0x1bc` | int | set to 10 by `SelectWeapon` | candidate |
| weapon `+0x31a` | u16 | def flags: 0x1 `allowUnderwater`, 0x2 `allowLand`, 0x4 `allowMultiplayer` (parser `0x285290`); 0x40/0x80 alt-fire toggle | candidate |
| weapon `+0x334` | int | def `slot` (`weaponslot` matches it) | candidate |
| weapon `+0x274..+0x27c` | 3 floats | def `offset` (view model offset, not the muzzle) | candidate |
| weapon `+0x258` | ptr | owning `kexPlayer` | candidate |
| `+0x1a4` | int | weapon entry count | candidate |
| `+0x1b0` | int | current weapon index | candidate |
| weapon `+0x270` | u8 | weapon state: 0 idle, 3 on a fire press, then 7, then 0 (run 2026-12-07) | confirmed |

Entry `i` is weapon def `i` of `defs/weaponInfo.txt` (`0x285290` looks up def index `i` for entry `i`; script `#define kWpn_*` in `defs/common.txt` agree): 0 Talon, 1 Blade, 2 Bow, 3 TekBow, 4 Pistol, 5 Magnum, 6 Tranq, 7 ChargeDart, 8 Shotgun, 9 Shredder, 10 PlasmaRifle, 11 Firestorm, 12 SunfirePod, 13 Bore, 14 PFM, 15 GrenadeLauncher, 16 MissileLauncher, 17 HarpoonGun, 18 TorpedoLauncher, 19 FlameThrower, 20 RazorWind, 21 Nuke, 22 Flare, 23 RaptorClaws, 24 Crossbow_MP (MP default, owned, no ammo key), 25 Plasma_MP, 26 Rocket_MP, 27 ChargeDart_MP, 28 AssaultRifle_MP, 29 Grenade_MP, 30 RidingGun, 31 Firestorm_MP, 32 Bore_MP. In multiplayer (`.data` `0xbb7c09` set) only defs with `allowMultiplayer` are selectable; puppet `+0x3a0` == 4 (underwater) requires `allowUnderwater`, else `allowLand`; == 8 blocks switching.

Switching (confirmed for bots, run 2026-12-07: the next tics fire the selected weapon): `SelectWeapon(player, index)` `0x3792e0` validates index, multiplayer and land/water flags (not ownership or ammo, except underwater in MP) and only writes `+0x1b4`/`+0x1bc`. `weapon <index>` (`0x259210`) checks owned and index != current, calls it, then sets HUD globals and, on a network client, sends the change. `weaponslot <0..11>` (`0x259b40`) cycles the owned, usable entries listed for that slot in `.data` `0xb550e0[slot]` (int lists ending in -1). Both take the player from `GetLocalPlayer(g_cmdSystem+0x1002c)`.

A bot's fire press (bit 0 for 10 tics every 120) took its starting weapon (index 24, no ammo) through 3 -> 7 -> 0 at nearly every press; the host's stayed 0 (run 2026-12-07).
- A client (non-host) receives players as packets in `0x26e650`, which sets `m_clientPlayerID`/active for its own local entries.

## Split-screen views

- `kexPlayLoop::Draw` `0x280c40` loops `localnum` 0-7; for each with the active flag it lays out the viewport (`0x37aec0`), creates `g_pRenderView[id]` on demand, and renders `players[m_clientPlayerID[localnum]]`. `kexPlayLoop::Start` asserts `g_pRenderView[pnum].Get()` for the same loop.
- `0x37aec0(kexPlayer *)`: `n` = slot 42 (active local views whose player has a puppet), `i` = slot 44 (localnum); `n < 2` full screen; `n == 2` halves by `r_verticalsplitscreen`; more: a grid. Single-view post-processing also keys off `n < 2` (`0x280dc1`).
- The view count depends only on the per-localnum active flag (and a puppet), not on how many `kexPlayer` slots are present. A player that is present (`+0x3a2`), spawned and in state 3 with its active flag clear has no viewport.

## Split-screen players in network games

Lobby driver vtables (`kexMultiplayerLobbyDriver`, 39 slots): `localLobbyDriver` `0x84ebb0`, `lanLobbyDriver` `0x850320`, `playfabLobbyDriver` `0x897800`. Slot 1 AddLocalPlayer, slot 2 local count, slot 6 IsHost. Lobby entries live in the driver's array at `+0x20` (count `+0x2c`); `lobbyPlayer_s` `+0x44` is-local, `+0x40` localnum.

| Fact | Evidence | Status |
|---|---|---|
| `AddLocalPlayer` `0xa3ef0` in a lobby or match: slot must be `< mgr+0x44`; then if `slot >= driver->slot2()` (with `mgr+0x48 & 8` the slot becomes the count), signs the slot in through `user_svc` and calls driver slot 1. Smaller slots return 0 without effect | Ghidra `0xa3ef0` | candidate |
| LAN slot 1 `0x102a40`: appends a plain `lobbyPlayer_s` (local, `playername`, `IsSplitscreen` when localnum > 0), increments the local count `driver+0xc8` (slot 2 `0x102d90`). No max-player check, no packet, **no lobby-player event 0** | Ghidra `0x102a40`; its only other callers are `CreateNewLobby` `0x1031c0` and `MoveToLobby` `0x1037c0`, which add every signed-in slot before the socket opens; run 2026-12-08 (LAN host, Endangered Species): after `addlocalplayer` the slot stays `present 0, state 0` | confirmed |
| LAN slot 6 IsHost `0x1067c0` = `driver+0xda & 1` (`CreateNewLobby` sets bit 0, `MoveToLobby` bit 1) | Ghidra | candidate |
| PlayFab slot 1 `0x1eb5b0`: refuses silently unless `slot < *0xb9dc24` and the playfab local user `*0xb9dc18 + slot*0x80` exists; then `PFLobbyAddMember` (async). On error logs `PFLobbyAddMember failure` (`multilobby`) and sets driver `+0x4c8` = 3, then `mgr` state 3 (`0xa48f0`): the lobby fails | Ghidra `0x1eb5b0` | candidate |
| PlayFab local users (`localPlayerObj_s`, stride 0x80, array at `0xb9dc18` inside `playfabServiceDriver` `0xb9dbd0`) are made by `UpdateUserCache` `0x1e93a0` when a `user_svc` slot reaches state 2 (`0x1d8b80`): `PartyCreateLocalUser`, `PFMultiplayerSetEntityToken`; needs a PlayFab entity for that slot (`user_svc` record `+0x90`) | disasm `0x1d8b80`, `0x1e93a0` | candidate |
| PlayFab completion: `ProcessLobbyStateChanges` `0x1e4e60` (`AddMemberCompleted`) -> `AddLocalMember` `0x1edc20` (sets `playername`, `platform`, `IsGuest`, `IsSplitscreen`, then `PartyAuthenticateLocalUser`). Event 0 is fired later by `AddPlayerToLobby` `0x1f6340` once a Party endpoint exists and driver `+0x4c8 == 2` | disasm | candidate |
| PlayFab local count slot 2 `0x1eb760` counts non-null pointers at `driver+0x468..+0x4a0` (8 local members) | Ghidra | candidate |
| Remote split-screen (LAN): a joining client sends 1-8 names; host `ConnectNewPlayer` `0x1099d0` checks `count + entries - 1 < driver+0xc0` (max players), makes one `udpLobbyPlayer` plus one `udpsubLobbyPlayer` (`+0x60` = parent) per extra name, sends `0xfd` (new players) to existing clients, the `0x80` welcome (`0x1071b0`: every entry in `+0x20`, local ones included) to the joiner, and fires event 0 per entry. Clients parse `0xfd` in `0x107dc0` (fires event 0). A client's split-screen count is fixed at connect | Ghidra `0x1099d0`, `0x1071b0`, `0x10c370` switch | candidate |
| Game-level player announce is message 7 (built only by `0x26a3c0`: id, name, skin, team u32, lobby id u64), handled on clients by `0x26e650` (case 7 of `0x271da0`; returns on the host). Sent only from `OnLobbyPlayerJoined` `0x268630` for a **remote** entry on the host: every present id to the joiner (`0x269350`), the new player to everyone (`0x269250`) | xrefs to `0x26a3c0`: only `0x268de2`, `0x268e19` | candidate |
| `OnLobbyPlayerJoined` for a host-**local** entry takes `players[localnum]`, sets present/name/skin and returns: no message 7, no game-mode spawn | Ghidra `0x268630` | candidate |
| Broadcasts (`0x269250`) and the per-tic snapshot `0x274130` go to lobby entries that are not local and whose `IsSplitscreen` is 0: sub-players share their main's connection. `IsSplitscreen` is read only there | Ghidra; string `0xb04140` | candidate |
| Per-tic snapshot `0x274130` (host, `0xba3aec == 2`, IsHost): one unreliable type-2 packet to every main remote entry, built per NetObj (table `*0xb0ff10`, count `0xb0ff1c`, stride 0x1608; `NetObj {}`), puppets serialized with their owner's (`puppet+0x228`) weapon and ammo state. Not a loop over player ids, and not filtered by local/remote | Ghidra `0x274130` | candidate |
| The game tick `0x247700` flushes each `kexPlayer`'s reliable buffer (`0x37cca0`, to its `+0x280` lobby entry) for ids 0-15 | Ghidra | candidate |
| `sv_maxplayers` cvar at `.data` `0xba35d0` (change handler `0x240690`); `kexmultiplayer maxplayers`; LAN limit `driver+0xc0`. No splitscreen check found in the add path; the only splitscreen refusal string is spectating (`0x3770e0`) | strings, xref | candidate |

| Firing the join ourselves on a LAN host: `0xfc530(0xa26c0(), 0, entries[count-1])` (as `localLobbyDriver` slot 1 does at `0xfbdfd`: `rcx` listener map, `edx` 0, `r8` the entry's `kexSharedPtr *`) runs `OnLobbyPlayerJoined`'s local branch: the slot becomes present; `gameMode->vfunc[20]` then spawns it. 3 bots played 3 minutes in a LAN game (run 2026-12-08, `src/dll/bots.c` `join_local`) | disasm `0xfbdf0..0xfbe0e`; run | confirmed |
| Message 7 for a host-local player: `0x269250(0x26a3c0(player))` (one argument, the message buffer `0xb0fee8` that `0x26a3c0` fills and returns) ran without error with no client connected; what a client does with it is untested | Ghidra `0x268630` tail; run 2026-12-08 | candidate |
| A remote joiner takes the first free player id, while a local entry always takes id = localnum. Setting the entry's localnum (`+0x40`) to a free id around the fired join puts the player at that id (`+0x120` = id, name and skin from it) and restoring it keeps the driver's slots; bots took ids 5-7 from local slots 1-3 and played 3 minutes (run 2026-12-08, `T2B_BOT_FIRST_ID=5`) | Ghidra `0x268630`; run | confirmed |

Consequence: a host's mid-match `addlocalplayer` in a LAN game creates a host lobby entry that no client hears about and fires no event 0, so the host has no `kexPlayer` for it unless the caller makes one (run 2026-12-08); unverified beyond that: in either driver remote clients get no message 7, so they have no `kexPlayer` (name, scoreboard) for it. Clients that join later get it through the welcome list and the message-7 loop over present ids. The puppet may still reach clients as a NetObj in the snapshot. In PlayFab the add needs a PlayFab-authenticated user for the slot and a failure takes the lobby down.

## Teams

`kexGameModeTDM` (Team Rok Match, `sv_gamemode` 2) vtable `0x8ad350`. Against `kexGameModeDM` (`0x8ab210`) it overrides slots 0, 1 (dtor), 6, 7 (name `$mp_team_rok_match`), 9 (tick `0x347680`), 12 (reset `0x3475d0`), 14 (`FindPlayerStart` `0x347790`), 17 (`OnKill` `0x347f20`), 20 (join `0x348330`), 21 (`PlayerBeginLevel` `0x3483e0`), 26 (`0x348550`), 27 (respawn on press `0x3494b0`), 35 (`Respawn(gm, id, spot)` `0x349120`), 36 (`IsTeamGame`: `0x56c50` returns 1; every other mode `0x276d0` returns 0) and 37 (`ChangeTeam(gm, id, team)` `0x348660`; base slot is a no-op). All `candidate` (Ghidra/capstone reads, no run).

| Fact | Evidence | Status |
|---|---|---|
| Team values: -1 `TEAM_NILL`, 0 `TEAM_RED`, 1 `TEAM_BLUE`, other `TEAM_INVALID` | formatter `0x37d8f0` (`cmp -1`, `test`, `cmp 1`); `ChangeTeam` prints `$mp_player_change_red` for 0, `_blue` for 1; host and bots read 0 and 1 (run 2026-12-08, Team Rok Match, 3 bots) | confirmed |
| `SetTeam(kexPlayer*, team)` `0x378ad0`: writes `+0x190`; if the player is local (`game` slot 44 >= 0) also calls the lobby driver slot 16 (`IsTeamGame`, host) and slot 17 (`localnum`, team as `"{}"`): PlayFab `0x1ece50` sets member key `team`, LAN/local drivers no-op (`0x2a0f0`). No colour, no network message | Ghidra `0x378ad0`; vtables `0x84ebb0`/`0x850320`/`0x897800` | candidate |
| Join (slot 20 `0x348330`): `0x335310` (state 3, frags/deaths zeroed, `SetTeam(-1)` on host/offline), then on a host broadcasts message `0x23` and spawns through `0x349580` -> `Respawn` | Ghidra | candidate |
| `Respawn` `0x349120` (host/offline): team not 0/1 -> `AutoAssign` `0x348f80`; team 0/1 with `sv_forcebalanceteams` != 0 and in-game red/blue counts differing by >= 2 -> `AutoAssign` too. Then picks a spawn (`0x347970`: farthest from in-game living enemies, teammates ignored), applies team colour `0x347460` | disasm `0x3491ed..0x349340`; bots joined mid-match came out 2 against 2 (run 2026-12-08, Team Rok Match, 3 bots) | confirmed |
| `AutoAssign(gm, id)` `0x348f80`: counts in-game (state 3) players per team, puts `id` on the smaller team (tie: random), `SetTeam`, on a host broadcasts `0x23` | Ghidra | candidate |
| `sv_forcebalanceteams` cvar at `.data` `0xbd1620`, default `"1"` (lobby option `$mp_lobby_forceteams`, "Auto Balanced Teams") | registration `0x1cf50` | candidate |
| `ChangeTeam(gm, id, team)` slot 37 `0x348660`: id <= 15, team 0/1 only. Network client: sends message `0x24 {id, team}` for its own local ids. Host/offline: with `sv_forcebalanceteams` refuses when the change leaves counts >= 2 apart (`You cannot unbalance teams...` printed locally if `IsLocalPlayerID(id)`, else sent to the player's lobby entry); else announces the change, `SetTeam`, broadcasts `0x23` and the chat line, and respawns the player (`0x349580`). Host handler of `0x24`: `0x2714a0`; team menu: `0x36eef0`/`0x36ef30` | Ghidra | candidate |
| Message `0x23 {u8 id, u32 team}` built by `0x26bb30(id, team)` and sent with `0x269250`; clients apply it in `0x2713b0` (`SetTeam(GetPlayer(id), team)`). Message 7 also carries `+0x190` and `0x26e650` calls `SetTeam` | Ghidra, xrefs to `0x378ad0` | candidate |
| Team colour `0x347460(player, team)`: puppet `+0x98` = 0, `+0xa0`/`+0xa8` = colour table `0x9f05b8` (red) or `0x9f0590` (blue), `+0x134` = 1, fires `_eventPlayerColour`; team outside 0/1 clears `+0x134`. Called only from `Respawn` and `PlayerBeginLevel` | Ghidra; xrefs | candidate |
| Friendly fire is off in TDM, with no cvar: the damage function `0x23a090` (victim, inflictor, ...; applies damage via `0x221490` -> victim slot 14) returns early when `IsTeamGame()`, the victim is a puppet, the attacker (inflictor's owner `+0x90`, or the inflictor itself, a puppet) has a `kexPlayer`, and both teams are >= 0 and equal. Self-damage is filtered the same way. Two puppet effect handlers (`0x383d50`, `0x383f90`, registered by puppet slot 31 `0x388570`) and auto-aim tracking `0x2864e0` also skip same-team sources | disasm `0x23a1fd..0x23a21e`, `0x383e0a`, `0x384005`; bots firing at teammates left them at 100 health (run 2026-12-08, Team Rok Match, 3 bots) | confirmed |
| Teammate test (engine idiom, no helper function): `gm->vfunc[36](gm)` (`+0x120`, `gm` = `*0xbb7c18`) && `a+0x190 >= 0` && `a+0x190 == b+0x190` | `0x23a090`; HUD `0x260150` keys colours off the same test; `t2b_teammates` in `src/dll/bots.c` uses it, and bots then fought only the other team (run 2026-12-08, Team Rok Match, 3 bots) | confirmed |
| Scoreboard rows (`0x264ae0`, drawn by `0x261c50`): every id 0-15 in state 2 or 3, with frags `+0x390`, deaths `+0x394`, team `+0x190`; team colour only for 0/1. Bots added mid-match show on their teams (run 2026-12-08, Team Rok Match) | Ghidra `0x264ae0`; run | confirmed |
| Team scores: `gm+0x68` int[2] (red, blue). `OnKill` `0x347f20` (host): killer `+0x390` += 1 and its team += 1; suicide: `+0x390` -= 1 and own team -= 1; victim `+0x394` += 1. Win check `0x347bb0`: team score >= `gm+0x1c` (limit) or time `gm+0x18` >= `gm+0x24` -> `0x347c60(gm, 0/1/-1)`. Reset by slot 12 `0x3475d0` | Ghidra | candidate |
| Survival's `Respawn` (`0x3463d0`, vtable `0x8ad030` slot 35) sets every player to team 0; its `IsTeamGame` (slot 36, `.rdata` `0x8ad150`) is `0x56c50`, true, so players do not damage each other | Ghidra; `.rdata` `0x8ad148`, `0x8ad150` | candidate |

For a bot on a chosen team (host): after `gameMode->vfunc[20](gm, id)` (which assigns the smaller team and spawns), call `gameMode->vfunc[37](gm, id, team)`; with `sv_forcebalanceteams` 1 it refuses an unbalancing move. Writing `+0x190` alone leaves the colour stale until the next respawn, tells no client, and the next `Respawn` overrides it when teams are unbalanced (or if it is not 0/1). Setting it before `vfunc[20]` is useless: join resets it to -1.

## Last Man Standing

`kexGameModeLMS` (Last Turok Standing, `sv_gamemode` 4: cvar help string `0x89b000`; name `$mp_lts`) vtable `0x8ab9f0`. Against DM it overrides every slot except 2-5, 8, 10, 15, 16, 18, 19, 23, 24, 28, 33, 34, 36-39. Main ones: 9 tick `0x3319c0`, 11 start `0x331d50`, 12 reset `0x331910`, 14 `FindPlayerStart` `0x331dc0`, 17 `OnKill` `0x3329b0`, 20 join `0x332da0`, 21 `PlayerBeginLevel` `0x332b80`, 22 level end `0x332f20`, 25 spectate `0x332fa0`, 26 unspectate `0x333210`, 27 respawn on press `0x333780`, 29/30 `0x331650` (returns `gm+0x49 || gm+0x4a`), 32 start intermission `0x332620(gm, seconds)` (DM no-op), 35 `Respawn(gm, id, spot)` `0x3333b0`. All `candidate` (Ghidra reads, no run).

| Fact | Evidence | Status |
|---|---|---|
| No lives: one life per round. Nothing reads `infinitelives` or any lives count; the only per-player LMS counter is round wins `kexPlayer+0x398` | `0x331ff0` increments `+0x398`; slots 20/21/22 zero `+0x390..+0x39b` | candidate |
| Round state in `gm`: `+0x48` round in progress, `+0x49` match over, `+0x4a` intermission, `+0x4c` countdown (tics, 60/s), `+0x68` `bool[16]` "plays next round" per id (0 = voluntary spectator). Reset (slot 12) clears all, `+0x4c` = 900 | Ghidra `0x331910`, `0x3319c0; run 2026-12-08 (3 bots, N64 Endangered Species): rounds started and ended as `+0x48` flipped, every 24-46 s, 15 s apart | confirmed |
| Round-win limit `gm+0x20` = `sv_pointlimit` (cvar `.data` `0xba3750`, default `"3"`, lobby `$mp_lobby_pointlimit`; the scoreboard shows it for mode 4). Copied by `NewMultiplayerGame` -> `0x2685b0` into `.data` `0xb0fe78`, then by slot 11. No time limit: the LMS tick never advances `gm+0x18` | `0x24d92f`, `0x2685cf`, `0x331d54`; `0x261da3` | candidate |
| Warmup (`+0x48`, `+0x4a`, `+0x49` all 0): free respawn on press (slot 27 -> `Respawn`). While fewer than 2 players are in state 3, `+0x4c` stays 900; else it counts down, then `+0x48` = 1, `0x332820` respawns every state-3 player, `$mp_new_round` | Ghidra `0x3319c0`, `0x332820` | candidate |
| Round end `0x331ff0` (after each kill and each tic in a round): alive = state 3 and puppet `+0x230 & 4` clear. 0 alive: draw; 1 alive: its `+0x398` += 1, and `>= gm+0x20` sets `+0x49`. Then `0x332100`: `+0x4a` = 1, `+0x4c` = 300 tics (600 on match over), `$mp_player_winround` / `$mp_player_victory` / `$mp_draw_game` | Ghidra | candidate |
| Intermission ends: `+0x48` = `+0x4a` = 0, `0x332660` brings back every present state-2 player with `+0x68[id]` set (slot 26: state 3, `Respawn`, puppet un-spectated), `$mp_beginning_nextround`; then warmup again. Match over: after the countdown `game` slot 67 `NewMultiplayerGame(1)`, as DM does | Ghidra `0x3319c0`, `0x332660`, `0x333210` | candidate |
| Death in a round: `OnKill` only scores (victim `+0x394` += 1, killer `+0x390` += 1, suicide `-1`). The dead player stays in state 3 with puppet `+0x230 & 4`; its fresh attack press after the respawn delay (slot 27, same test as DM) with `+0x48` set calls slot 25: state 2, `0x3791d0` (health 0, puppet `+0x230 |= 0xc`, collision off), `0x389700(puppet, 1)` (puppet `+0x230 |= 0x80000`, spectator), `+0x68[id]` = 1 (plays next round). Outside a round the press respawns | Ghidra `0x3329b0`, `0x333780`, `0x332fa0`, `0x389700` | candidate |
| Eliminated (state 2): slot 27 requires state 3, so presses do nothing for the game mode; the puppet stays (hidden, health 0, `0x80000`) until slot 26 | Ghidra `0x333780`, `0x3791d0` | candidate |
| Join (slot 20 `0x332da0`), host/offline: `0x335310` (state 3, team -1, scores 0) and `Respawn`; if `+0x48` (round in progress): state 2, `0x3791d0`, `0x389700(puppet, 1)`, i.e. spectator until the next round. Always `+0x68[id]` = 1 (message `0x26c080(id, 1)` to the player). No join-lock time otherwise | Ghidra | candidate |
| `PlayerBeginLevel` (slot 21): present players state 3 and respawned, except those with `+0x3a1` (set by level end, slot 22, for state 2 with `+0x68[id]` 0: voluntary spectators), which stay state 2 | Ghidra `0x332b80`, `0x332f20` | candidate |
| `Respawn` `0x3333b0`: state 3, spot farthest from living state-3 players, LMS loadout (12 weapons from `.rdata` `0x8ab9d8`, skipped with puppet `+0x230 & 0x100000`), health 250 (`0x437a0000`) in puppet `+0x70` and `kexPlayer+0x1dc` | Ghidra | candidate |

For bots (host): a bot added in warmup plays at once; one added during a round (`+0x48` set) is a spectator until the next round, then the engine revives it. The round starts only 15 s after at least 2 players are in state 3. Pressing attack while dead is harmless in a round (eliminates, which the engine would treat the same at round end) and needed in warmup. Runtime reads: round active `gm+0x48`; eliminated = `state == 2` (or state 3 with puppet `+0x230 & 4`, dead and not yet pressed); plays next round `gm+0x68[id]`; round wins `kexPlayer+0x398` against `gm+0x20`; `gm` = `*0xbb7c18`, mode byte `.data` `0xbb7c09` == 4.

## Frag Tag

`kexGameModeFragTag` (`sv_gamemode` 3, name `$mp_frag_tag`, `source\game\gameMode\gameModeFragTag.cpp`) vtable `0x8ab558`, object size 0xb8 (factory `0x32dbb0`). Against DM it overrides slots 0, 1 (dtor), 6, 7 (name), 9 (tick `0x32e070`), 12 (reset `0x32dda0`), 14 (`FindPlayerStart` `0x32e460`), 17 (`OnKill` `0x32eac0`), 18 (`0x32ed90`, drops the tag), 20 (join `0x32ede0`), 21 (`PlayerBeginLevel` `0x32ee50`), 26 (unspectate `0x32efb0`), 27 (respawn on press `0x32fef0`, same test as DM) and 35 (`Respawn(gm, id, spot)` `0x32fa90`); 11 (start), 36 (`IsTeamGame` false) and the rest are DM's or the network base's. All `candidate` (Ghidra reads, no run).

| Fact | Evidence | Status |
|---|---|---|
| One player is the **monkey**: `gm+0xa8` = its player id (int, -1 none). Reset (slot 12) sets -1. The HUD shows `$hud_youaremonkey` ("collect the talisman") when the mode byte is 3 and `gm+0xa8 == kexPlayer+0x120`, else `$hud_killmonkies` | `0x32dda0`; HUD `0x2647d2..0x2647f5; Run 2026-12-08 (3 bots, N64 Endangered Species, `src/dll/bots.c` `t2b_monkey`): the logged id changed 5 times in 5 minutes, and hunters fired only at that id | confirmed |
| Choosing the monkey: every tic outside intermission (`gm+0x4c` 0), if `gm+0xa8 < 0` or that player's state is not 3, draw ids from a shuffled bag of 0..15 (`0x32f410`, static array `.data` `0xcd56d8`; a refill avoids the current monkey) up to 17 times until a state-3 player comes out; announce `$mp_player_monkey`, broadcast `0x26dcc0(id)`, respawn the new monkey (`0x32ffc0` -> slot 35). No delay: a monkey exists as soon as one player is in state 3. A dead monkey stays in state 3, so it stays the monkey | Ghidra `0x32e070` | candidate |
| Becoming the monkey (`Respawn` with `id == gm+0xa8`; on clients the `0x26dcc0` handler `0x2727cb` writes `gm+0xa8` and calls `0x32f710`): skin = the `defs/skinInfo.txt` entry with key `heyheywearethemonkees` (`Monkey`: `speedScalar 1.5`, radius and height 81.92; reset copies its name to `gm+0x80`), applied by `0x379e00(player, skin, 1)`; puppet `+0x230 \|= 0x100000 \| 0x200000`; then the tag is respawned (`0x32f0c0`). Every other `Respawn` clears both bits and restores the player's own skin (`+0x150`) | Ghidra `0x32fa90` tail, `0x32f710`, `0x379e00` | candidate |
| Monkey limits: `0x100000` is the `lockweapon` bit, tested by the weapon and ammo pickups' `OnTouch` (`0x279920`, `0x279d20`), so the monkey takes no weapons or ammo. It keeps the normal respawn loadout (`0x378c80`, `ownedMP` weapons; health 100, `0x379120`). No reader of `0x200000` found (byte scans for `test`/`and`/`bt` near `+0x230`); whether the monkey can fire is open | Ghidra; scans | candidate |
| Tag pickup: `kexFragTagPickup` (vtable `0x89e610`, `defs/actors/tagPickup.txt`, type 1723 = `0x6bb`, radius 81.92). `RespawnTag` `0x32f0c0` (host): removes the old tag (`gm+0xb0`, refcounted pointer), spawns a new one at the spot farthest from living state-3 players (`0x32e8d0`: max over spots of the min distance; spots `gm+0x68` array, count `gm+0x74`, filled by `0x32e640` with generator actors of `generatorType` 0, or with warp points 20001 and DM starts 1120 when there are none), stores it in `gm+0xb0`, sends `0x26cc90(netid, 0x6bb, pos)`. Origin at tag `+0x20` | Ghidra `0x32f0c0`, `0x32e8d0`, `0x32e640` | candidate |
| Tag `OnTouch` (pickup slot 16 `0x27af20`): the toucher must be a puppet, the mode a FragTag and the toucher's id `== gm+0xa8`; nobody else can take it. Then `0x32f7c0`: monkey `+0x390` += 1, win check, `$mp_player_nomonkey`, `gm+0xa8` = -1 (broadcast), the old monkey respawns as a normal player; the next tic picks a new monkey. Taken within about 82 + 82 units horizontally ([items.md](items.md#touching)) | Ghidra `0x27af20`, `0x32f7c0; Run 2026-12-08 (3 bots, N64 Endangered Species, `src/dll/bots.c` `t2b_monkey`): monkey bots heading for `gm+0xb0`'s origin scored there 4-26 s after becoming the monkey | confirmed |
| Scoring: `OnKill` `0x32eac0` (host) drops the victim's current weapon as a pickup at its origin (weapon entry `+0x338` = pickup type), then `0x330030`: victim `+0x394` += 1; only when the killer (inflictor `+0x10` puppet -> `+0x228`) is another player and the victim is the monkey: killer `+0x390` += 1, `$mp_player_tagged`. Killing a non-monkey scores nothing; suicide costs nothing. A killed monkey stays the monkey and respawns as one, which moves the tag | Ghidra `0x32eac0`, `0x330030; Run 2026-12-08 (3 bots, N64 Endangered Species, `src/dll/bots.c` `t2b_monkey`): `+0x390` reached 8, 9 and 13 for the bots, mostly from killing the monkey | confirmed |
| End: DM's win check `0x32c7f0`: a state-3 player with `+0x390 >= gm+0x1c` (`sv_fraglimit`, cvar `.data` `0xba3650`, default `"20"`, via `.data` `0xb0fe74` and slot 11 `0x32c410`), or time `gm+0x18 >= gm+0x24` (when > 0): highest `+0x390` wins (tie -1) -> `0x32c950`. `gm+0x20` (point limit) is unused | Ghidra `0x32c7f0`; `0x11e90`, `0x24d8a1`, `0x2685c6` | candidate |
| No damage rule: `IsTeamGame` is false, and FragTag's class id (`.data` `0xb14c88`) is read only by its registration (`0x1c2ee`), the `0x26dcc0` client handler and the tag's `OnTouch`; players damage and kill each other as in DM | rip-relative scan for `0xb14c88` | candidate |
| `Respawn` `0x32fa90`: state 3, spot from `gm+0x50` (count `gm+0x5c`; warp points and DM starts, `0x32c660`) farthest from other living state-3 players, normal loadout, then the monkey branch above. Join (slot 20) = `0x335310` + `Respawn` + broadcast `0x26dcc0(gm+0xa8)` | Ghidra | candidate |

For bots (host): `gm` = `*0xbb7c18`, mode byte `.data` `0xbb7c09` == 3. Who is it: `*(int *)(gm+0xa8)` (-1 none); am I it: that `== kexPlayer+0x120` (or puppet `+0x230 & 0x200000`). Non-monkeys score only by killing the monkey; other kills score nothing (the victim still drops its weapon). The monkey scores only by touching the tag: `*(void **)(gm+0xb0)` non-null with `+0x68` clear, origin `+0x20` (or the one live `0x89e610` object on the list `0xbb7bf0`); it cannot take weapon or ammo pickups. Becoming the monkey or dropping it respawns the player elsewhere, so a route in progress goes stale.

## InstaRok

`kexGameModeInstaGib` (Insta Rok, `sv_gamemode` 6: help string `0x89b000`; name `$mp_insta_rok` in slots 6/7 `0x330580`/`0x330810`; `source\game\gameMode\gameModeInstaGib.cpp`) vtable `0x8ab778`. Against DM it overrides slots 0 (class info `0xb14cb0`), 1 (dtor), 6, 7, 14 (`FindPlayerStart` `0x3308e0`, DM starts 1120 only), 17 (`OnKill` `0x330ac0`), 20 (join `0x330cb0` = `0x335310` + spawn `0x331480`), 21 (`PlayerBeginLevel` `0x330ce0`), 26 (unspectate `0x330e40`), 27 (respawn on press `0x331380`, same test as DM: dead, state 3, puppet `+0x74` > `+0x4d8` + 180) and 35 (`Respawn(gm, id, spot)` `0x330f50`); tick (9), start (11), reset (12) and the rest are DM's. All `candidate` (Ghidra reads, no run).

| Fact | Evidence | Status |
|---|---|---|
| Loadout: `Respawn` skips DM's loadout (`0x378c80`); it clears every entry's owned byte (`+0x198[i]+8`), sets entry 10 (PlasmaRifle) owned and its ammo count to its ammo def's first int, and makes 10 current (`+0x1b0` = 10, `+0x1b4` = -1, `+0x1bc` = 0; old weapon lowered `0x287e40`, new raised `0x288180`). Skipped when puppet `+0x230 & 0x100000` | Ghidra `0x330f50; Run 2026-12-08 (3 bots, N64 Endangered Species): bots held weapon 10 throughout (our switch code takes only owned weapons) | confirmed |
| Health 1: after `0x379120` (100) `Respawn` writes 1.0 (`0x3f800000`) to `kexPlayer+0x1dc` and puppet `+0x70`, so any damage kills. No damage rule of its own: class info `0xb14cb0` is referenced only by its registration (`0x1c389`, `0x1c39e`, `0x1c423`) and slot 0 | Ghidra `0x330f50`; rip-relative sca; Run 2026-12-08 (3 bots, N64 Endangered Species): bots fought at health 1, the HUD showed 1 | confirmed |
| Infinite ammo: the ammo consumers `0x379b60` (primary, entry `+0x10`) and `0x379c10` (alt, `+0x18`) subtract nothing when the mode byte is 6 (as with cheat bit `.data` `0xbb7c0c & 4`) | Ghidra; `cmp byte [0xbb7c09], 6` at `0x379ba0`, `0x379c4c`, the only two | candidate |
| No pickups from generators: generator WaitTick `0x3030b0` returns at once for `generatorType` 0 when the mode byte is 4 or 6 ([items.md](items.md)). Weapon and ammo pickups' `OnTouch` (`0x279920`, `0x279d20`) have no mode test, so a pickup placed without a generator would still be taken | Ghidra `0x3030b0` (`(mode - 4) & 0xfd == 0`) | candidate |
| Weapon: PlasmaRifle (`kWpn_PlasmaRifle`, script `TurokPlasmaRifle`), particle `Plasma` (type 9), 25600 u/s, no gravity ([projectiles.md](projectiles.md)); one fire event per `ATK1` cycle (`anims/Weapon_Plasma_Rifle.anim` holds one 9.0); the script plays the rest of `ATK1` faster (x64 in MP) once its track time reaches 0.5. `allowUnderwater` FALSE. Has a scope (`projectileSnipe` `kParticle_PlasmaSnipe`) | defs, script, anim | candidate |
| `OnKill` `0x330ac0` (host): DM's without the weapon drop. Inflictor must be a puppet; nothing in intermission (`gm+0x4c`); victim `+0x394` += 1; killer `+0x390` += 1, suicide -1; then DM's win check `0x32c7f0` (`sv_fraglimit` `gm+0x1c`, time `gm+0x18 >= gm+0x24`) | Ghidra `0x330ac0`, `0x32ccc0` | candidate |
| `Respawn` spot: farthest from other living state-3 players over `gm+0x50` (`0x32c660`), as DM | Ghidra | candidate |

For bots (host): mode byte `.data` `0xbb7c09` == 6. Keep weapon 10: `SelectWeapon` does not check ownership, so switching by the near/far list would arm a bot with a weapon it does not own. Expect no pickups (hunt the nearest enemy). One hit kills, ammo is unlimited, the shot is a 25600 u/s particle. Underwater the rifle is not usable. Runtime reads: `+0x1b0` == 10, puppet `+0x70` == 1.0 after a spawn, entry 10's ammo count unchanged after firing, frags `+0x390`.

## Rok Mix

`kexGameModeRNG` (Rok Mix, `sv_gamemode` 5, name `$mp_rok_mix` in slots 6/7 `0x3362a0`/`0x336530`; `source\game\gameMode\gameModeRNG.cpp`) vtable `0x8abe78`. Against DM it overrides slots 0 (class info `0xb14d40`), 1 (dtor), 6, 7, 14 (`FindPlayerStart` `0x336600`, DM starts 1120 only), 20 (join `0x3367e0` = `0x335310` + spawn `0x336b50`), 21 (`PlayerBeginLevel` `0x336810`), 26 (unspectate `0x336970`) and 27 (respawn on press `0x336a80`, same test as DM). Tick (9), reset (12), `OnKill` (17) and `Respawn` (35, `0x32d350`) are DM's. All `candidate` (Ghidra/capstone reads, no run).

| Fact | Evidence | Status |
|---|---|---|
| Spawn `0x336b50(gm, id)` (host; every spawn path: slots 20, 21, 26, 27): DM's `Respawn(gm, id, -1)` (`0x32d350`: DM loadout `0x378c80`, spot farthest from others), then, unless puppet `+0x230 & 0x100000`, gives one random weapon: with about 4% chance entry 21 (Nuke) with 1 ammo, otherwise `table[rand % 19]` from `.rdata` `0x8abe58` with its ammo def's `+0` (max) | Ghidra `0x336b50`; table bytes; the probability from simulating the decompiled LCG expressio; Run 2026-12-08 (3 bots, N64 Endangered Species): bots fought with 17 different weapons in 2 minutes, including the Nuke (21) once | confirmed |
| Random table `0x8abe58` (19 bytes): 3 TekBow, 4 Pistol, 5 Magnum, 7 ChargeDart, 8 Shotgun, 9 Shredder, 10 PlasmaRifle, 11 Firestorm, 13 Bore, 14 PFM, 15 GrenadeLauncher, 16 MissileLauncher, 19 FlameThrower, 25 Plasma_MP, 26 Rocket_MP, 27 ChargeDart_MP, 28 AssaultRifle_MP, 29 Grenade_MP, 31 Firestorm_MP | `pe.py` read | candidate |
| Give: `0x379890(player, w, ammo)` (the weapon-pickup give, [items.md](items.md)) adds the ammo up to max and sets owned; then `SelectWeapon(player, w)` (`0x3792e0`) once, and message `0x1d {id, w, ammo}` (`0x26de20`) to clients. The default loadout stays owned. Nothing re-selects or re-gives later: no mode tick, and DM's `Respawn` loadout clears the random weapon at the next spawn | Ghidra `0x336b50`, `0x379890`, `0x378c80`; slot 9 is DM's `0x32c300` | candidate |
| Pickups: generators drop a spawned `kexWeaponPickup` at once and disable themselves (`0x302db7`, the only `cmp [0xbb7c09], 5` in `.text`); ammo, health and other generator pickups stay. DM's `OnKill` `0x32ccc0` still drops the victim's current weapon as a `kexWeaponPickup` (`+0x27c` giveAmmo = the victim's ammo count), so death drops are the only weapon pickups | Ghidra `0x302c40`, `0x32ccc0`; byte scan of all `0xbb7c09` reads | candidate |
| Scoring and end: DM's (`OnKill` `0x32ccc0`: killer `+0x390` += 1, suicide -1, victim `+0x394` += 1; win check `0x32c7f0`) | vtable slots 9, 12, 17 = DM | candidate |

For bots (host): mode byte `.data` `0xbb7c09` == 5. The mode selects the random weapon once per spawn and never forces it, so our periodic `SelectWeapon` does not fight the mode; the random weapon is owned with full ammo and wins whenever our near/far lists rank it above the loadout. Of the table, PFM (14) and Nuke (21) are in neither list and never used; Bore (13), the launchers (15, 16, 26, 29) are only in the far list. Ammo pickups for unowned weapons are still taken (`0x279d20` checks only the ammo entry), so value ammo by owned weapons. Weapon pickups appear only as death drops. Runtime reads after a spawn: the owned non-default entry (`+0x198[w]+8`) is in the table or 21, its ammo count equals its def's max, `+0x1b4`/`+0x1b0` == w; no generator weapon pickups on the map.

## Raptor-Fest

`kexGameModeSurvival` (Raptor Fest, `sv_gamemode` 7, `source\game\gameMode\gameModeSurvival.cpp`) vtable `0x8ad030`, object size 0xb0 (factory `0x344690`). Against DM it overrides slots 0, 1 (dtor), 6, 7 (name `$mp_raptorfest`; loads `defs/raptorFestInfo.txt`), 9 (tick `0x345130`), 12 (reset `0x344b70`), 14 (`FindPlayerStart` `0x3454a0`), 17 (`OnKill` `0x345a20`), 20 (join `0x345c90`), 21 (`PlayerBeginLevel` `0x345de0`), 22 (level end `0x345f80`), 25 (spectate `0x346000`), 26 (unspectate `0x346270`), 27 (respawn on press `0x3467b0`), 34 (false, `0x276d0`; DM true), 35 (`Respawn` `0x3463d0`) and 36 (`IsTeamGame` true). All `candidate` (Ghidra reads, no run).

| Fact | Evidence | Status |
|---|---|---|
| `gm` fields: `+0x18` elapsed s, `+0x1c` frag limit, `+0x24` time limit s, `+0x48` intermission countdown (tics), `+0x4c` intermission, `+0x50` spawn timer s (15 at reset), `+0x78` monsters spawned (hydra: last live count), `+0x80` spawn spots (`kexActor *[]`, count `+0x8c`), `+0x98` started (first monster spawned), `+0x99` `bool[16]` plays per id. Reset zeroes `+0x18`, `+0x78`, `+0x4c`, `+0x98` | Ghidra `0x344b70`, `0x345130`, `0x344d90` | candidate |
| Spawn spots (`0x345680`): actors of type (`+0x80`) 20001 (warp point) whose region set lacks flag 0x40000, and DM starts 1120. Monsters spawn at a random spot; players respawn at the spot farthest from living state-3 players | Ghidra `0x345680`, `0x344d90`, `0x3463d0` | candidate |
| No waves: spawning is continuous. Tick (host, not intermission): `+0x50 -= 1/60`; while no player is alive it is held at 15, so the first monster comes 15 s after a player is alive. When it runs out, a cycle spawns up to `sv_rf_minperplayer` x alive players monsters while the live count is below `alive + 7 + spawned/32` (the `/32` term only from 32 spawned), capped at `sv_rf_maxenemies`. Each spawn sets `+0x98` and `+0x50` = 5 s, minus 0.5 s per 24 spawned (not below 0.5) | Ghidra `0x345130`, `0x344d90` | candidate |
| `sv_rf_hydra` (`.data` `0xbd14a0`, default `"0"`, "Kill one enemy, two come back..."): non-zero replaces the cycle: one monster first, then each cycle spawns 2 x (last live count - live count), up to `sv_rf_maxenemies`, and stores the live count in `+0x78`. Not a boss | registration `0x1cc50`; Ghidra `0x345130` | candidate |
| `sv_rf_minperplayer` (`.data` `0xbd1520`, default `"1"`, "The cost each player has for the minimum enemy count"), `sv_rf_maxenemies` (`.data` `0xbd15a0`, default `"100"`) | registrations `0x1cd10`, `0x1cdd0` | candidate |
| Monster types: `defs/raptorFestInfo.txt` `{id, weight, pause}` (table `.data` `0xb14f78`, count `0xb14f84`, stride 12); a spawn draws by weight among entries with `pause` <= monsters spawned: Raptor 300 (from 0), Raptoid 200 and Leaper 1000 (16), Endtrail 201 (32), Guardian 501 and Sentinel 500 (48), Gunner 602 (64), Drone 709 (80). All are plain `kexActor`s (vtable `0x898d58`) with a `kexEnemyAIComponent` (`defs/actors/enemies.txt`): health 20-40; Endtrail, Guardian, Sentinel, Gunner and Drone have ranged attacks (`attackWeaponRadius` 1228-2048), Raptor and Leaper melee and leap (`attackCombatRadius` 82-154, `attackLeapRadius` 164-307) | Ghidra `0x3447a0`, `0x344d90`, `0x346d90`; defs | candidate |
| Live-enemy count `0x344cd0` (the engine's own): object list `0xbb7bf0`, is-a `kexActor`, actor flags `+0x84 & 4` clear, health `+0x70` > 0, and `GetComponent(actor, kexEnemyAIComponent class info .data 0xb14790)` (actor vtable slot 25, `0x2220b0`: walks components `+0x170`, count `+0x17c`) non-null. Counts every AI actor on the level, not only spawned ones | Ghidra `0x344cd0`, disasm `0x2220b0; Run 2026-12-08 (3 bots, N64 Endangered Species, `t2b_monsters_scan` in `src/dll/fight.c`): the filtered list gave bots up to 5 monsters at once to fight; 100 of them died while bots fought them | confirmed |
| Death sets actor flag `+0x84 \|= 4`: actors at `0x221666`, puppets in `0x384110` (after `gm->vfunc[17]`) | disasm | candidate |
| Monster world component: `+0xd4` radius, `+0xd8` wallRadius, `+0xdc` touchRadius, `+0xe0` height, `+0xe8` heightOffset (property registrations `0x327310`..`0x327810`); the spawn effect is placed at origin z + `wc+0xe0` | disasm; Ghidra `0x344d90; Run 2026-12-08 (3 bots, N64 Endangered Species, `t2b_monsters_scan` in `src/dll/fight.c`): aiming at origin z + `+0xe8` + 0.6 x `+0xe0` hit: bots scored 88 kills | confirmed |
| Scoring: the AI death `0x2dfba0` (`enemyAIDeath.cpp`; also `0x2e07d0` for state 0x37), mode byte 7, host, not intermission: the damage source (`DamageInfo[2]`) is-a `kexPuppet` -> its `+0x228` `kexPlayer` `+0x390` += 1. `OnKill` (player deaths) only counts `+0x394` and drops the victim's weapon as a pickup | Ghidra `0x2dfba0`, `0x2e07d0`, `0x345a20; Run 2026-12-08 (3 bots, N64 Endangered Species, `t2b_monsters_scan` in `src/dll/fight.c`): bot `+0x390` rose to 25, 26 and 37 | confirmed |
| Lives: before `+0x98` a dead player respawns on press (slot 27). After it, the press (dead, state 3, puppet `+0x74` > `+0x4d8` + 180) calls slot 25: state 2, `0x3791d0`, spectator. One life per match | Ghidra `0x3467b0`, `0x346000` | candidate |
| Join (slot 20) after `+0x98`: state 2, spectator until the next level (`PlayerBeginLevel` puts present players in state 3 and respawns them) | Ghidra `0x345c90`, `0x345de0` | candidate |
| End `0x3457c0` (tick, `OnKill`; only once `+0x98`): a state-2/3 player with `+0x390 >= +0x1c` wins; otherwise, before the time limit, the match ends when no state-3 player has a puppet with `+0x84 & 4` clear: highest `+0x390` > 0 wins (tie or none: draw); at the time limit highest `+0x390`. `0x32c950`: `+0x4c` = 1, `+0x48` = 600 tics, then `NewMultiplayerGame(1)` | Ghidra `0x3457c0`, `0x32c950`, `0x345130` | candidate |
| `Respawn` `0x3463d0`: state 3, `SetTeam(0)`, health 100 (`0x379120`), normal MP loadout (`0x378c80`). Generators still produce pickups (WaitTick stops only in modes 4 and 6, [items.md](items.md)) | Ghidra | candidate |
| Friendly fire: none (`IsTeamGame`, all team 0, [Teams](#teams)). Slot 34 false makes `0x23a090` scale damage by the hit joint's multiplier (render mesh joint table `+0x1c`), and keeps clip bit 0x400000 for shots (`0x20fe98`): hit location counts here, unlike other MP modes | disasm `0x23a6f3..0x23a713`, `0x20fe98` | candidate |
| `HitScan` reports a monster as a player: `Clip_ActorBoxes` `0x216750` tests every actor with a world component (`+0x188`), skipping `+0x84 & 2`, and `& 4` (dead) without clip bit 0x200; a hit writes result 4 and `out+0` = the actor's world component, actor = `wc+8` | Ghidra `0x216750; Run 2026-12-08 (3 bots, N64 Endangered Species, `t2b_monsters_scan` in `src/dll/fight.c`): the player line-of-sight test found monsters unchanged | confirmed |

For bots (host): mode byte `.data` `0xbb7c09` == 7, `gm` = `*0xbb7c18`. Each tic walk `0xbb7bf0` for objects with vtable `0x898d58`, `+0x68` clear, `+0x84 & 4` clear, `+0x70` > 0 and a component with vtable `0x8a7188` in `+0x170[0..+0x17c)` (type `+0x80`, origin `+0x20`, world component `+0x188`). Aim at origin z + `wc+0xe8` + 0.6 x `wc+0xe0`; seen when `HitScan` returns 0, or 4 with `*(out+0)+8` the monster. Players are all friends. Add bots before the first monster (`gm+0x98` 0): later they join as spectators, and a dead bot pressing attack is out for the match.

## Swimming

Static reads (Ghidra and capstone); rows marked confirmed were checked by a run. `wc` = puppet `+0x188`, `mc` = puppet `+0x190`, `set` = `*(*(wc+0x68)+0x18)` (the region's set record, flags u32 at `+0`), cmd = the `kexPlayer`'s command.

| Fact | Evidence | Status |
|---|---|---|
| Puppet mode `+0x3a0` (u16), dispatched by the puppet tick `0x387310`: 0 ground `0x3817b0`, 1 jump `0x381d10`, 2 climb `0x380230`, **3 swimming at the surface `0x38efb0`, 4 underwater `0x38f260`**, 6 `0x37f910`, 7 ledge pull-up (inline), 8 riding `0x384da0`, 9 `0x382530` | switch in `0x387310` Run 2026-12-08 (City-4 pool, out/runs/20261208-swim/city4-pool-goals.log): a swimming bot read 4 under water and 3 at the surface. | confirmed |
| Water surface height = float `set+0x20`; water = `set & 0x20000001 == 1` (Water without Shallow Water) | `0x329c70`, `0x386110`, `0x38efb0`, `0x30b8b0` all read it so Run 2026-12-08 (City-4 pool, out/runs/20261208-swim/city4-pool-goals.log): `set` is the region's set pointer (`*(region+0x18)`); the pool read -1382, and the surface hold sat 50..100 below it. | confirmed |
| Water level `wc+0xc0` (int), set by the world component update `0x329c70`: 3 under (`z + wc+0xe0 < set+0x20 - 5.12`), 1 out (`z >= set+0x20 - 5.12`), 2 at the surface (between); 0 when not water or the water is shallower than 30.72 (`set+0x20 - Region_FloorZ(region, origin)`). `wc+0xe0` = def `height` (92.16, parser `0x3274b0`) | `0x329c70`; constants `0x93b934` 5.12, `0x93ba24` 30.72 Run 2026-12-08 (City-4 pool, out/runs/20261208-swim/city4-pool-goals.log): level 3 in mode 4, 2 in mode 3. | confirmed |
| A change of `wc+0xc0` fires `OnWaterDive` (3), `OnWaterEnter` (2), `OnWaterExit` (1, 0). Puppet handlers (bound in `0x388570`): Enter `0x38f470` -> mode 3 (from mode 4 it also sets `+0x230` 0x2000, the gasp sound); Dive `0x38f650` -> mode 4; Exit `0x38f760` -> mode 0. Enter and Dive scale horizontal velocity by `mc+0x70` (0.5) and zero thrust `+0x25c`. Entering a region (`0x384580`) also fires Dive/Exit | `0x329c70`, `0x388570`, handlers | candidate |
| Swim move `0x38e260` (both modes): direction from yaw `+0x38` **and pitch `+0x3c`**: forward = (sin yaw·cos pitch, cos yaw·cos pitch, -sin pitch), so positive pitch (looking down) swims down; side uses the matching right vector. Each tic velocity `mc+0x84` += forward·(`+0x494` - `+0x498`) + right·(`+0x49c` - `+0x4a0`) + forward·thrust `+0x25c` | quaternion in `0x38e260`; sin `0x7c6de0`/cos `0x7c33c0` (the eye point in `0x387310` uses them so) | candidate |
| Speeds approach (`0x16e9a0`, step = posture accel) the active posture's front/back/side speed, scaled by cmd `+0x2c`/`+0x30` when the axis is >= 1e-5, else by buttons 0x4/0x8/0x10/0x20; released, they fall by the deaccel. `Player_Swimming`: front 0.2, back 0.15, side 0.18, accel/deaccel 0.17, `turnFactor` 0.5 (look deltas halved), `bAllowThrust` TRUE (`defs/postureInfo.txt`). The torpedo launcher's `Player_Swimming_Torpedo` (front 0.5, no thrust) replaces it while held (`0x387e60` copies the posture to `+0x458..+0x493`: front `+0x458`, accel `+0x478..`, thrust `+0x490`) | `0x38e260`, `0x387e60`, posture parser `0x2827c0` (field order) | candidate |
| Thrust: the first tic of a forward press (bit 0x4 with held counter cmd `+0x5c` == 1), or forward axis > 0.9 (times a cvar-derived factor, 1 by default), with `bAllowThrust` and `+0x25c` < 0.001, sets `+0x25c` = 3.0 (sound 0x7d1/0x7d2); it decays by 0.8 per tic. An axis held at 1 re-fires it whenever it has decayed | `0x38e260`; decay `0x38efb0`/`0x38f260` (`0x93b574` 0.2) | candidate |
| Mode 4, jump held (bit 0x2): `+0x230` |= 0x20 and velocity z += front speed `+0x458` (0.2) per tic: hold jump to rise. Crouch (0x40) is not read by any swim function: there is no swim-down button, only pitch | `0x38e260` end; bit tests in `0x38e260`/`0x38efb0`/`0x38f260` Run 2026-12-08 (City-4 pool, out/runs/20261208-swim/city4-pool-goals.log): jump held with pitch up lifted a bot from the floor (-1536) to the surface (vz +2..+4). | confirmed |
| Mode 3: a jump press with `+0x230 & 0x20` clear -> mode 1 (jump), `+0x230` |= 0x30, velocity z += 1.024, then the jump tick. `0x20` stays set while jump is held from underwater and clears on the first mode-3 tic without jump: **release jump for one tic at the surface, then press it** | `0x38efb0` (`0x38f103`, `0x38f15d`) Run 2026-12-08 (City-4 pool, out/runs/20261208-swim/city4-pool-goals.log): releasing for one tic, then pressing, left the water up the Climb wall every time (4-6 s from the floor). | confirmed |
| Mode 3 after a dive (`+0x230 & 0x2000`) and pitch < 0.698 rad (40°): origin z eases (0.25/tic) to `set+0x20 - 40.96` (head above water). Looking down more than 40° releases the hold | `0x38efb0` (`0x93b610`, `0x93ba40`) | candidate |
| Jump tick `0x381d10`: while jump stays held (`+0x230 & 0x10`), velocity z eases toward `jump.maxSpeed` 21.3 (rate 0.125) and is capped at `jump.minSpeed` 9.57, then the hold ends; horizontal move is the ground one (`0x380da0`). Hitting a wall the move reports while facing it (`-sin yaw·n.x - cos yaw·n.y >= 0`) enters climb mode 2 (`0x37fad0`); falling (vz < 0) against a wall tries a ledge grab `0x37fc10`. Still in deep water below `set+0x20 - 5.12` and falling: `wc+0xc0` = 0, so the next update re-fires Enter/Dive | `0x381d10` | candidate |
| Ledge grab `0x37fc10` (always on in multiplayer, `g_ledgeGrabbing` otherwise): probe from z + viewHeight (100) + 10.24, 40.96 forward along yaw; grabs a non-water, non-wall region whose floor lies 0 .. 0.85·92.16 (78.3) below the probe point (floor z + 31.9 .. z + 110.2), wall normal within ~18° of the view (dot >= 0.95). Then mode 7 pulls the puppet onto the ledge | `0x37fc10` (`0x93b988`, `0x93b64c`, `0x93b674`) | candidate |
| Climb walls: swim modes move with clip `0x30e185` (has `CF_ALLOWCLIMB`) but never enter climb mode; posture `bAllowClimb` FALSE. Only the jump (and ground) tick enters mode 2, so a Climb/Ladder wall is reached from the water by jumping into it from the surface | `0x38efb0`, `0x38f260`, `0x381d10` | candidate |
| Drowning `0x386110` (every puppet tick): while mode 4 and under water, `+0x268` += 1/60 (seconds under); else 0. Warnings at `+0x64c`/2 and `+0x64c`/1.2; past `+0x64c` (40 s, set in `0x382a60`) damage `max(1, (150 - health)/25)` with flag `DF_DROWN` 0x20 every `+0x650` (2.5 s). River of Souls (set `+4` & 2) kills (99999) without item 0x111c (`0x38ee50`) | `0x386110`, `0x382a60`, `0x296fe9` (`DF_DROWN` = 0x20) Run 2026-12-08 (City-4 pool, out/runs/20261208-swim/city4-pool-goals.log): `+0x268` counted up to 0.9 s in mode 4 and read 0 in mode 3 (damage untested). | confirmed |
| Movement component water branch (`mc+0x9c & 0x10`, `0x30b8b0`): velocity *= `waterFriction` `mc+0x78` (0.95) per tic; under water and slower than 0.1, z velocity -= a term easing toward `waterGravity` `mc+0x7c` (0.2). Whether a swimming puppet has that flag (seen set only from `wc+0xd0 & 0x100`, anti-gravity) is open, so drag and idle sinking are unconfirmed | `0x30b8b0`, parser `0x30ab20`/`0x30a980` | candidate |

For bots: read `+0x3a0` (3 surface, 4 under), `wc+0xc0` and `set+0x20` for the surface height. Swim toward a point by yaw as on land and pitch = -atan2(dz, horizontal distance) with forward held (pitch is the only way down; hold jump to rise faster). To leave: reach the surface (mode 3) beside the exit, face the wall, release jump one tic, then press forward and jump together; a jump at 9.57 u/tic peaks roughly 75 above the surface hold (`set+0x20 - 40.96`) if def gravity 0.6 applies per tic, and a ledge whose floor is within z + 31.9 .. z + 110 at the descent is grabbed, a Climb wall is climbed. Runtime check: log `+0x3a0`, `wc+0xc0`, origin z, `set+0x20`, `mc+0x84..+0x8c` and `+0x268` while a bot crosses a pool.

## Climbing

Static reads (Ghidra and capstone); rows marked confirmed were checked by a run. `W` = the wall's facing yaw `atan2(n.x, n.y) + π` (into the wall), with `n` the region plane `+0x100/+0x104/+0x108`, `d` `+0x10c`; `top` = the highest vertex z of the region (`+0x28/+0x30/+0x38`, z at `+8`). Yaw convention: forward = (sin yaw, cos yaw); `0x7c26e0` is `atan2(x, y)`, `0x16e6b0(&a, b)` the wrapped difference a − b.

| Fact | Evidence | Status |
|---|---|---|
| Mode 2 is set only by `0x37fad0(puppet, region)`, called from the ground tick (two sites) and the jump tick. It needs `+0x230 & 1` clear; sets `+0x230 \|= 0x80` (stroke running), `+0x254` = 6.0 (stroke timer), `+0x250` = n.z·1.024, zeroes velocity and clears `mc+0x9c & 4` | `mov word [..+0x3a0], 2` only at `0x37faed`; callers `0x381976`, `0x381c92`, `0x38200c` | candidate |
| Gate for every path: entering a Climb wall from a non-wall region passes the crossing test `0x21a7d0` only if the puppet's **yaw is within 0.698 rad (40°) of W** (`|yaw − W| <= 0.698`), the target has region flag 0x10, the move has `CF_ALLOWCLIMB`, and `top` > end z + 1.024. Then (with `CF_DROPOFF`, which all puppet moves carry): moving into the face (delta·n <= 0) with the end point behind the plane (n·end + d <= 0) stores the wall in `trace+0x28`, cuts the move at the edge crossing (`trace+0x48`) and allows it. Over 40° off, the wall blocks the move when its top is >= 0.05 above the crossing and the 2D move points into the face: the puppet slides or stalls, never climbs | `0x21ad89..0x21ae4f` (yaw = owner `+0x38`, owner = state `+0xa8`), `0x21ae5d..` (stores `+0x28`) Run 2026-12-08 (out/runs/20261208-swim/{lair-climb,moonlit-ladder,city4-ladder}.log): squared up to W before the wall, bots entered mode 2 on Lair region 288, Moonlit region 323 and City-4 region 146, where aiming 40-90° off had stalled them. | confirmed |
| `trace+0x28` is also set by the move finisher `0x218870` when the origin ends inside a Climb region (current `wc+0x68`) moving into it (delta·n <= 0) with z + 1.024 < `top` (no yaw test: covers entering from an adjacent wall region, where the crossing test allows wall → wall) | `0x218870` (`*(trace+0x28) = region` after `FUN_140218150`) | candidate |
| Ground tick `0x3817b0`, path A: standing (`0x32a6d0` true, so the region is not a wall) with `bAllowClimb` and `0x327aa0(region at tick start, yaw)`: region flag 0x10, n.z <= 0.5, facing (−sin yaw·n.x − cos yaw·n.y >= 0). Only a steep Climb region without Wall 0x8 and Slope Test 0x2000 qualifies | `0x381956..0x381976`, `0x327aa0` | candidate |
| Ground tick, path B (the usual one): after the walk move (clip 0x92e185, has `CF_ALLOWCLIMB`), `bAllowClimb`, `trace+0x28` = wall R, facing R (same 90° test), origin z < `top`(R) and **origin on or in front of R's plane (n·origin + d >= 0)**: origin = `trace+0x48`, region = R, mode 2. If the plane test fails, the move was still cut at the edge: the puppet stands at the foot every tic without climbing | move `0x381a28..`, tests up to the call at `0x381c92` | candidate |
| Jump tick `0x381d10`: after its move (clip 0x90e085, `CF_ALLOWCLIMB`), `trace+0x28` = R and facing R (90° test): xy = `trace+0x48`, region = R, mode 2. No plane, height or ground test, so a jump into the face climbs where the ground path B stalls; the 40° crossing gate still applies | `0x381f0f..0x38200c` | candidate |
| `bAllowClimb` = puppet `+0x493` (posture byte `+0x3b`, default TRUE; FALSE for `Player_Crouching`, swimming and riding postures): a crouching puppet (crouch held in mode 0, or a region with flag 0x100) never climbs | parser `0x282b6c`/`0x282ba0`, copy `0x387e60`, crouch `0x3816c0`; `defs/postureInfo.txt` | candidate |
| Climb tick `0x380230`, each tic: origin projected onto the wall plane (origin −= (n·origin + d)·n); yaw += cmd `+0x14`, then clamped to W ± 0.7 rad; pitch eases to 0 (×0.95 per tic), cmd `+0x18` is ignored; velocity zeroed | `0x38038f..`, `0x3805c0..0x3806e0` | candidate |
| Strokes: forward axis cmd `+0x2c` >= 1e-5 or button 0x4, while no stroke runs (`+0x230 & 0x80` clear), starts one: `+0x230 \|= 0x1080`, `+0x250` = 0, hand `+0x26c` ^= 1. While a stroke runs, `+0x254` += 0.25 per tic; below 8.0 `+0x250` = 4.096 (**Ladder** set bit 0x2000000: 3.072); at 11.0 the stroke ends (`+0x254` = 0, 0x80 cleared). Every tic `+0x250` −= `+0x250`/8 (Ladder: /16). So holding forward gives back-to-back 44-tic strokes; releasing it stops after the current stroke and the puppet hangs (no gravity in mode 2). Back, side, crouch and pitch do nothing | `0x380564..`, `0x380920..0x3809c0`; constants `0x93b588` 0.25, `0x93b978` 8, `0x93b9a0` 11, `0x93b904` 4.096, `0x93b8a8` 3.072, `0x93b9c0` 16 Run 2026-12-08 (out/runs/20261208-swim/{lair-climb,moonlit-ladder,city4-ladder}.log): forward held in mode 2 climbed 0 to 310 in about 2.6 s (Moonlit, Ladder). | confirmed |
| Climb move: when yaw faces the wall (−sin yaw·n.x − cos yaw·n.y >= 0, always true after the clamp), velocity = (sin yaw, cos yaw, 0)·`+0x250`·`+0x290`³, moved by `WorldComponent_Move` with clip 0x24185; the move pushes an origin behind a wall plane back out along `n` (`0x218870` tail), so the net motion runs up the plane. The resulting vertical speed per stroke was not derived (`+0x290` is a scale the posture speeds are also multiplied by) | `0x380838..0x380a95` (direction = matrix row (sin, cos, 0) times (1,0,0), constants `0x93c530`, `0x93bfd0`) | candidate |
| Leaving: (1) at a tic where a stroke runs, the current region must still be a Climb wall (flag 0x10 and Wall 0x8, or with 0x2000 n.z <= 0.5); otherwise mode 0, 0x80 cleared, `+0x250` = 0. This is the top exit: the climb move carries the origin into the floor region above and the next stroke tic hands over to the ground tick. There is no pull-up from climbing (mode 7 is set only by the jump tick's ledge grab `0x37fc10`, at `0x37ffdd`). (2) A jump press (cmd `+0x50 & 2`) between strokes calls `0x3800c0`: mode 1, `+0x230 \|= 0x130`, velocity 2.944 along yaw + π (away from the wall), then the jump tick. There is no climbing down | `0x3804d5..0x380532` region test, `0x3806fc` -> `0x3800c0`; mode 7 store `0x37ffdd` Run 2026-12-08 (out/runs/20261208-swim/{lair-climb,moonlit-ladder,city4-ladder}.log): at the top the mode returned to 0 and the bot walked on, every time. | confirmed |
| Climb (region 0x10) vs Ladder (set 0x2000000): entry and exit read only region flags 0x10/0x8/0x2000; the Ladder bit only changes the stroke speed (3.072 vs 4.096) and decay (/16 vs /8). A Ladder set on a region without 0x10 is not climbable | reads of `**(region+0x18) & 0x2000000` only at `0x3805a7`/`0x3807cd` in `0x380230` | candidate |

For bots: before a Climb wall (region flags 0x10 and 0x8), turn to W and walk the last stretch straight at the wall's lower edge with forward axis 1, no crouch, no jump; yaw must be within 40° of W when the origin crosses the edge (route points at an angle to the wall miss it). If the mode stays 0 at the foot for ~10 tics while facing W, press jump for one tic (release first) with forward held: the jump tick enters mode 2 without the plane test. In mode 2 hold forward axis 1 every tic, keep steering yaw to W, never press jump (it pushes off); at the top the mode turns 0 by itself, keep walking forward onto the ledge. Runtime check: log `+0x3a0`, `+0x230 & 0x80`, `+0x250`, `+0x254`, origin z, `wc+0x68` (flags, set) and yaw − W while a bot climbs Lair, City-4 and Moonlit Mayhem.

## Open

- Raptor-Fest: whether the monsters' AI targets host-local bot puppets as it does players; whether world component `+0xe0` is the def's `height` unscaled by `initialScale` 0.5.
- InstaRok: how long one PlasmaRifle `ATK1` cycle lasts and whether a 10-tic press fires; whether a plasma impact damages its shooter (in non-team modes the sweep `0x23b240` does not exempt the shooter or its owner, unlike SP and Raptor Fest); whether any map places pickups without a generator.
- Frag Tag: whether the monkey can fire (`0x200000` has no reader found); whether health pickups also refuse `0x100000`; what slot 18 is.
- LMS: whether a spectator's attack press does anything outside the game mode (spectator camera cycling); what slots 29/30 gate.
- Whether every damage path goes through `0x23a090` (hitscan, melee, explosions); a teammate hit by a path that bypasses it would take damage.
- What `ChangeTeam`'s refusal message does when sent to a host-local bot's lobby entry.
- Whether a puppet whose `kexPlayer` is absent on a client is drawn there from the snapshot; whether `0x274130` skips NetObjs of puppets in state 0.
- Whether clients accept message 7 for a host-local id (`0x26e650` takes any id; it sets local mapping only for the client's own local entries): needs a second machine.
- What PlayFab entity `user_svc` gives a secondary split-screen slot on Steam (guest / custom id?).
- Whether gameplay (input, HUD, `IsLocalPlayer`) needs the active flag for a local player whose view we suppress; how a player with `+0x3a2` but no local flag reads input (see [input.md](input.md)).
- Whether the next map in the same match re-runs `SetupLocalPlayers` (it does not run on `kexPlayLoop::Start`); so a mid-match `addlocalplayer` player may come back without a view, which suits bots.
- Whether calling `gameMode->vfunc[20](gm, id)` after `addlocalplayer` spawns a local player mid-match as it does a remote one.
- `vfunc[14]` spawns puppets for absent ids too; what `0x3791d0` does to them.
- `mgr+0x4c` values (2 = in game from `0x244450`); slot 39's array; `+0x3a1`; score and frag fields.

## RVA table

| Name | RVA | Evidence | Status |
|---|---|---|---|
| `kexTurokGame::SetClientPlayerID` (slot 38) | `0x2460b0` | writes `game+0x17ca8[l]`, `game+0x141e8[l]` | candidate |
| slot 39 (second per-localnum id) | `0x2461b0` | writes `game+0x17cb0[l]` | candidate |
| `SetLocalActive` / `IsLocalActive` (slots 40, 41) | `0x2462a0` / `0x246330` | `game+0x17cb8[l]` | candidate |
| `NumLocalViews` (slot 42) | `0x246870` | counts active with puppet | candidate |
| `LocalNumOfPlayer` (slot 44) | `0x246a90` | -1 when not local | candidate |
| `SetupLocalPlayers(count)` (slot 45) | `0x2463c0` | clamps 1..8; `testsplitscreen` and lobby start | candidate |
| `LocalPlayer(localnum)` (slot 47) | `0x246590` | `m_clientPlayerID` assert | candidate |
| `ClientPlayerID(localnum)` (slot 48) | `0x246680` | same assert | candidate |
| `IsLocalPlayer(kexPlayer*)` (slot 49) | `0x246770` | loop over active localnums | candidate |
| `GetPlayer(id)` (slot 52) | `0x246af0` | `game+0x14228+id*0x3a8` | candidate |
| `SetPlayerActiveInGame(id)` (slot 53) | `0x246b80` | its log string | candidate |
| `kexTurokGame::NewMultiplayerGame` (slot 67) | `0x24d840` | its log strings | candidate |
| `kexTurokGame::Start` (slot 2) | `0x243710` | registers lambdas named `Start@kexTurokGame` | candidate |
| lobby-state lambda body | `0x244450` | state 2 -> `SetupLocalPlayers`, `InGame`, `NewMultiplayerGame` | candidate |
| lobby-player lambda | `0x252060` | vtable `0x89c550` slot 2 | candidate |
| `OnLobbyPlayerJoined` | `0x268630` | event 0 handler | candidate |
| `OnLobbyPlayerLeft` | `0x268f50` | event 1 handler | candidate |
| client player-joined packet | `0x26e650` | sets local mapping on clients | candidate |
| `localLobbyDriver::AddLocalPlayer` | `0xfba10` | vtable `0x84ebb0` slot 1; `IsSplitscreen` | candidate |
| `localLobbyDriver` local count | `0xfc350` | slot 2, `driver+0x2c` | candidate |
| lobby-player listener map | `0xa26c0` | static at `0xc65c30` | candidate |
| `AttachPuppet(puppet, id)` | `0x389490` | `players[id]+0x118 = puppet`, `puppet+0x228 = player` | candidate |
| `kexGameModeDM::FindPlayerStart` (vfunc 14) | `0x32c480` | its log strings | candidate |
| `kexGameModeDM` vfunc 20 (player joined) | `0x32d0b0` | `0x335310` + `0x32d800` | candidate |
| `kexGameModeDM` vfunc 21 (`PlayerBeginLevel`) | `0x32d0e0` | called per id by `kexPlayLoop::Start` | candidate |
| `kexGameModeTDM` vtable | `0x8ad350` | RTTI | candidate |
| TDM vfunc 20 (join) / 21 (`PlayerBeginLevel`) | `0x348330` / `0x3483e0` | vtable slots | candidate |
| TDM vfunc 35 `Respawn(gm, id, spot)` | `0x349120` | auto-assign, colour | candidate |
| TDM vfunc 36 `IsTeamGame` (true) / others (false) | `0x56c50` / `0x276d0` | `mov al,1` / `xor al,al` | candidate |
| TDM vfunc 37 `ChangeTeam(gm, id, team)` | `0x348660` | `sv_forcebalanceteams` message | candidate |
| TDM vfunc 17 `OnKill` | `0x347f20` | team score `gm+0x68` | candidate |
| `SetTeam(kexPlayer*, team)` | `0x378ad0` | writes `+0x190` | candidate |
| TDM `AutoAssign(gm, id)` | `0x348f80` | smaller team | candidate |
| team colour `(kexPlayer*, team)` | `0x347460` | `_eventPlayerColour` | candidate |
| team message `0x23` builder `(id, team)` / client handler | `0x26bb30` / `0x2713b0` | Ghidra | candidate |
| damage with team filter | `0x23a090` | `IsTeamGame` + `+0x190` compare | candidate |
| `sv_forcebalanceteams` cvar | `.data` `0xbd1620` | registration `0x1cf50`, default `"1"` | candidate |
| `kexGameModeLMS` vtable | `0x8ab9f0` | RTTI | candidate |
| LMS tick (slot 9) / round-end check / round result | `0x3319c0` / `0x331ff0` / `0x332100` | `$mp_new_round`, `$mp_player_winround` | candidate |
| LMS round start / next-round revive | `0x332820` / `0x332660` | Ghidra | candidate |
| LMS join (20) / `PlayerBeginLevel` (21) / level end (22) | `0x332da0` / `0x332b80` / `0x332f20` | vtable slots | candidate |
| LMS spectate (25) / unspectate (26) / respawn on press (27) | `0x332fa0` / `0x333210` / `0x333780` | vtable slots | candidate |
| LMS `Respawn` (35), health 250 | `0x3333b0` | `0x437a0000` | candidate |
| remove puppet from play `(kexPlayer*)` | `0x3791d0` | health 0, `+0x230 \|= 0xc` | candidate |
| set puppet spectating `(puppet, bool)` | `0x389700` | `+0x230` bit `0x80000` | candidate |
| `sv_pointlimit` cvar | `.data` `0xba3750` | registration `0x12010`, default `"3"` | candidate |
| `kexGameModeFragTag` vtable | `0x8ab558` | RTTI | candidate |
| FragTag tick (9) / reset (12) / `OnKill` (17) / `Respawn` (35) | `0x32e070` / `0x32dda0` / `0x32eac0` / `0x32fa90` | vtable slots | candidate |
| FragTag join (20) / `PlayerBeginLevel` (21) / respawn on press (27) | `0x32ede0` / `0x32ee50` / `0x32fef0` | vtable slots | candidate |
| FragTag monkey id | `gm+0xa8` (int, -1 none) | HUD `0x2647e8`, tag `OnTouch` `0x27af20` | candidate |
| FragTag tag pickup pointer | `gm+0xb0` | `RespawnTag` `0x32f0c0` | candidate |
| FragTag `RespawnTag` / tag spot pick / tag taken / kill scoring / make monkey (client) | `0x32f0c0` / `0x32e8d0` / `0x32f7c0` / `0x330030` / `0x32f710` | Ghidra | candidate |
| `kexFragTagPickup::OnTouch` (slot 16) | `0x27af20` | monkey only | candidate |
| `sv_fraglimit` cvar (-> `gm+0x1c`) | `.data` `0xba3650` | registration `0x11e90`, default `"20"` | candidate |
| DM win check (frag limit, time) | `0x32c7f0` | Ghidra | candidate |
| `kexGameModeInstaGib` vtable (Insta Rok, mode 6) | `0x8ab778` | RTTI; slot 7 `$mp_insta_rok` | candidate |
| InstaGib `Respawn` (35): weapon 10 only, health 1.0 | `0x330f50` | Ghidra | candidate |
| InstaGib `OnKill` (17) / join (20) / `PlayerBeginLevel` (21) / respawn on press (27) | `0x330ac0` / `0x330cb0` / `0x330ce0` / `0x331380` | vtable slots | candidate |
| ammo consume primary / alt (none in mode 6) | `0x379b60` / `0x379c10` | `cmp [0xbb7c09], 6` | candidate |
| `kexGameModeSurvival` vtable (Raptor Fest, mode 7) / `kexGameModeRNG` (Rok Mix, mode 5) | `0x8ad030` / `0x8abe78` | slot 7 `$mp_raptorfest` / `$mp_rok_mix` | candidate |
| RNG `FindPlayerStart` (14) / join (20) / `PlayerBeginLevel` (21) / unspectate (26) / respawn on press (27) | `0x336600` / `0x3367e0` / `0x336810` / `0x336970` / `0x336a80` | vtable slots | candidate |
| RNG spawn with random weapon `(gm, id)` | `0x336b50` | Ghidra; calls DM `Respawn` `0x32d350` | candidate |
| RNG random weapon table (19 bytes) | `.rdata` `0x8abe58` | read by `0x336b50` | candidate |
| give weapon `(player, w, ammo)` | `0x379890` | Ghidra | candidate |
| message `0x1d` weapon given `(id, w, ammo)` | `0x26de20` | Ghidra | candidate |
| Survival tick (9) / reset (12) / `OnKill` (17) / join (20) / `PlayerBeginLevel` (21) | `0x345130` / `0x344b70` / `0x345a20` / `0x345c90` / `0x345de0` | vtable slots | candidate |
| Survival spectate (25) / unspectate (26) / respawn on press (27) / `Respawn` (35) | `0x346000` / `0x346270` / `0x3467b0` / `0x3463d0` | vtable slots | candidate |
| Survival spawn monster / live-enemy count / alive players / end check / spawn spots | `0x344d90` / `0x344cd0` / `0x344c40` / `0x3457c0` / `0x345680` | Ghidra | candidate |
| `sv_rf_hydra` / `sv_rf_minperplayer` / `sv_rf_maxenemies` cvars | `.data` `0xbd14a0` / `0xbd1520` / `0xbd15a0` | registrations `0x1cc50` / `0x1cd10` / `0x1cdd0`; defaults `"0"`, `"1"`, `"100"` | candidate |
| Raptor Fest monster table `{id, weight, pause}` / count | `.data` `0xb14f78` / `0xb14f84` | Ghidra `0x3447a0` | candidate |
| `kexActor::GetComponent(actor, classInfo)` (slot 25) | `0x2220b0` | disasm | candidate |
| `kexEnemyAIComponent` class info / vtable | `.data` `0xb14790` / `0x8a7188` | name at `+0x10`; RTTI | candidate |
| AI death (scores `+0x390` in mode 7) | `0x2dfba0` | `enemyAIDeath.cpp` assert | candidate |
| DM end of match `(gm, winner id or -1)` | `0x32c950` | `$mp_draw_game`, `+0x4c` = 1, `+0x48` = 600 | candidate |
| game mode byte (`sv_gamemode`) | `.data` `0xbb7c09` (`game+0x14129`) | `0x24db07` | candidate |
| `SetViewport(kexPlayer*)` | `0x37aec0` | `r_verticalsplitscreen` | candidate |
| `kexPlayLoop::Start` / `Draw` | `0x280500` / `0x280c40` | `g_pRenderView[pnum]` assert, view loop | candidate |
| players array | `.data` `0xbb7d08` (`game+0x14228`) | stride `0x3a8`, 16 | candidate |
| `m_clientPlayerID[8]` / active `[8]` | `.data` `0xbbb788` / `0xbbb798` | `game+0x17ca8` / `+0x17cb8` | candidate |
| `g_pRenderView[16]` | `.data` `0xbc6df0` | Draw/Start | candidate |
| current game mode | `.data` `0xbb7c18` (`game+0x14138`) | PlayLoop::Start | candidate |
