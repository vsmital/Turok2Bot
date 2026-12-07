# Input

Build 22373491. How local player N's input becomes its puppet's movement each tic, and where a DLL can synthesize it. All entries `candidate` (static reading; nothing run yet).

## Path per tic

1. Events (`Engine_DispatchEvents` -> `kexTurokGame::Responder` `0x248b20`) carry a local user index at event `+4` (outside 0..7 becomes 0). Key, mouse-button and gamepad-button events (types 0, 2, 4, 5, 8, 9) go to the engine action system (`0x6dd00`), which updates that user's action state. Mouse motion (type 6), gamepad axes (7) and sensor (0xc) events are queued per user at `0xbc66b0`, `0xbc67b0`, `0xbc68b0` + user·0x20.
2. Once per frame, `kexTurokGame` slot 5 (`0x244a30`) copies each player's command (`players[i]+0x00..0x88`, i = 0..7 by player id) to `players[i]+0x88` (previous command), then clears the per-frame fields of the static `cmd[i]`.
3. `kexTurokGame::Tick` (`0x247700`), for each `localnum` 0..7 with `game+0x17cb8[localnum] != 0`, builds `cmd[localnum]` (static array at `.data` `0xbc69b0`, stride 0x88, 8 entries, ctor `0x27c820`):
   - `0x27e070(cmd, localnum)`: buttons and held counters from user `localnum`'s action state.
   - `0x27c860(cmd, localnum)`: mouse deltas -> `+0xc/+0x10`, yaw/pitch deltas `+0x14/+0x18`.
   - `0x27d0d0(cmd, localnum)`: gamepad sticks and sensor -> `+0x34..+0x48`, turn rate `+0x1c/+0x20`, adds to `+0x14/+0x18`.
   - `0x27de70(cmd)`: left stick `+0x34/+0x38` with dead zone -> move axes `+0x30`/`+0x2c`.
   - Host or offline (no lobby driver, `mgr+0x4c` 0 or 3, or driver `vfunc[6]` (`+0x30`) true): copies the 0x88 bytes to `*(game+0x141e8+localnum·8)` = `&players[m_clientPlayerID[localnum]]` (`game+0x14228` + id·0x3a8). So a `kexPlayer` begins with its command.
4. `0x272d60` (`kexMultiplayerManager::SendPacket` caller): only when a lobby driver is active and driver `vfunc[6]` is false (a network client), serialises per active local slot the buttons (`cmd+0x50`) and move axes (`cmd+0x2c`, `+0x30`) with player state; host-side local players are never sent.
5. `loop->vfunc[4]` (play loop tick) runs the world; puppets read their owner's command (below).
6. After the tic, Tick clears `cmd[localnum].buttons` (`0x247e54`..`0x247ec4`).

## Command layout (`cmd[]` entry = first 0x88 bytes of `kexPlayer`)

| Off | Type | Meaning | Evidence |
|---|---|---|---|
| +0x00 | ptr | current event while the action system runs | Responder `0x248b20` sets then clears |
| +0x08 | u8 | flag, cleared with +0x00 | same |
| +0x0c, +0x10 | float | raw mouse x, y this frame | `0x27c860` |
| +0x14 | float | yaw delta (radians-like; added to puppet `+0x38`) | written `0x27c860`/`0x27d0d0`, read `0x385c50` |
| +0x18 | float | pitch delta (added to puppet `+0x3c`, clamped) | same |
| +0x1c, +0x20 | float | gamepad turn rate (smoothed, survives frames) | `0x27d0d0` |
| +0x2c | float | forward axis, >0 forward, <0 back; ±1 | written `0x27de70`, read `0x380da0` (`+0x494`/`+0x498`) |
| +0x30 | float | side axis, >0 right, <0 left | `0x27de70`; `0x380da0` (`+0x49c`/`+0x4a0`) |
| +0x34, +0x38 | int | left stick raw | `0x27d0d0`, `0x27de70` |
| +0x3c, +0x40 | int | right stick raw | `0x27d0d0` |
| +0x44, +0x48 | float | sensor (gyro) look | `0x27d0d0` |
| +0x4c | int | crouch-toggle state machine (0, 1, 2, -1) | `0x27e070`, crouch-toggle cvar `0xbc6630` |
| +0x50 | u16 | buttons, bit = action id | `0x27e070` ORs `1<<id`; script `kPlayer::Buttons` = `0x282bc0` `movzx eax, word [rcx+0x50]` |
| +0x54 | int[12] | tics each action 0..11 has been held (0 when up) | `0x27e070`; `kPlayer::ButtonHeldTime(i)` = `0x293740` reads `+0x54+i·4` |
| +0x88 | 0x88 bytes | previous command (per frame) | slot 5 `0x244a30` |

Movement reads analog first: if `|+0x2c|` is above a threshold it wins, else bits 2/3; likewise `+0x30` vs bits 4/5 (`0x380da0`). Posture code reads bit 6 (crouch) through puppet `+0x228` -> `kexPlayer` (`0x3816c0`), jump bit 1 (`0x380ae0`), fire bit 0 and alt-fire bit 7 (`0x37a930`).

## Actions and buttons

Registered by `kexTurokGame` slot 1 (`0x241b60`) through `AddAction` (`0x6dfc0`, `{u8 id; kexStr name}`); the script enum `EnumPlayerButtons` (`0x29f686`) matches `1<<id`:

| id | action | bit | | id | action | bit |
|---|---|---|---|---|---|---|
| 0 | `attack` | 0x1 | | 8 | `scopezoomin` | 0x100 |
| 1 | `jump` | 0x2 | | 9 | `scopezoomout` | 0x200 |
| 2 | `forward` | 0x4 | | 10 | `weaponwheel1` | 0x400 |
| 3 | `backward` | 0x8 | | 11 | `weaponwheel2` | 0x800 |
| 4 | `strafeleft` | 0x10 | | 12 | `+scoreboard` | not in `buttons` |
| 5 | `straferight` | 0x20 | | 13, 14 | `mapzoomin`, `mapzoomout` | not in `buttons` |
| 6 | `crouch` | 0x40 | | 15 | `pushtotalk` | not in `buttons` |
| 7 | `+altattack` | 0x80 | | | | |

There is no "use" action: none of the 16 is one. Weapon switching is a command, not an action: `weapnext` (`0x2595a0`), `weapprev` (`0x259910`), `weaponslot` (`0x259b40`), `weapon` (`0x259210`) read the issuing local user from `g_cmdSystem+0x1002c`, which `Cmd_ExecuteText` (`0x1525b0`) sets from its third argument (`r8d`, so far called "source"). `Cmd_ExecuteText(0, "weaponslot 3", localnum, 0, 0)` should switch local player `localnum`'s weapon; `weaponslot` takes a slot 0..11, `weapon` a weapon index ([players.md](players.md#weapons-kexplayer)).

## Engine action state (per local user)

- `*0xb95950`: array of per-user tables, count `*0xb9595c` (grown by `0x6e660`). Each table (0xab68 bytes): 0x723 key slots of 0x18 (binding lists), then `+0xab48` action-state array, count `+0xab54`, `+0xab60` dirty flag.
- Action state entry, stride 0xc: `int state` (`!= 0` held; negative = one-shot press, which a reader negates and then clears the entry), `+8` time (0x7fffffff when idle).
- Actions array (names) at `*0xb95968`, count `*0xb95974`, stride 0x40: `+0` id, `+8` name `kexStr`.

## Devices

Every source carries the user index in the event; `0x27e070`/`0x27c860`/`0x27d0d0` take `localnum` as the user. Which user the keyboard/mouse events get (presumably 0) and how SDL gamepads are assigned to users (cvar `in_profilejoybuttons`: "player one" gets no controller, controllers pass to the next slot) were not traced.

## Injection

Our hook replaces `kexTurokGame` slot 4, so everything above (fill, copy, world tick, clear) runs inside the original `0x247700` we call. Options, best first:

1. **Detour `0x27de70`** (`void(cmd *)`, leaf, called once per active slot per tic just before the copy to the player): call the original, then if `cmd == image+0xbc69b0 + slot·0x88`, overwrite `+0x2c`, `+0x30`, `+0x14`, `+0x18`, `+0x50` and `+0x54..` (held counters). Runs after the engine's own fill and before both the copy and the world tick; needs an inline hook (no vtable).
2. **Write `cmd[slot]` before calling the original Tick** from our existing hook: `+0x50` is ORed (survives), `+0x14/+0x18` are added to, `+0x2c/+0x30` are only overwritten when the slot's stick is outside the dead zone. Works without a new hook, but `0x27e070` zeroes the held counters of buttons its own action state does not hold, so `ButtonHeldTime` stays 0 (charge weapons may care), and the yaw/pitch deltas persist for every tic of a frame until slot 5 clears them.
3. **Write the engine action state** of user `slot` (`*0xb95950[slot] + 0xab48`) for buttons and let `0x27e070` do the rest; analog still needs option 1 or 2.

In every case `game+0x17cb8[slot]` must be non-zero, or the slot is skipped.

## Look (`0x385c50`)

- Confirmed (run 2026-12-07): a bot writing pitch delta = wanted - current, with wanted = -atan2(dz, horizontal distance), holds puppet `+0x3c` on the wanted value in radians (0.32 for 0.32): positive pitch looks down. Yaw 0 faces +y (`atan2f(dx, dy)`), positive turns right.

- `+0x14`/`+0x18` are radians. Look multiplies each by puppet `+0x474` (posture `turnFactor`, default 1, riding 0.5; less while a weapon with flags 0xc0 charges), wraps the delta and the result to [-pi, pi], adds to yaw `+0x38` / pitch `+0x3c`, and clamps pitch to [puppet `+0x46c`, `+0x470`] degrees · pi/180 (posture `minPitch`/`maxPitch`, default -90/90). Mouse sensitivity (`cl_mSensitivityX/Y`, `cl_mScale`) is applied earlier, in `0x27c860`; nothing else scales a delta we write.
- Sign: `0x27c860` adds +mouse x to yaw and +mouse y (negated when `cl_minvertlook`) to pitch; with SDL's relative motion (right and down positive) a positive yaw delta turns right and a positive pitch delta looks down. Yaw 0 then faces +y, matching `atan2f(dx, dy)`. Run check pending.
- Both deltas are zeroed while `0x37b100(player)` returns an object with `+0x34` or `+0x35` set. Roll `+0x40` takes -0.3·yaw delta when a view-roll cvar is on, clamped ±0.15 (±0.5 underwater).

## Open

- Whether `addlocalplayer`'s slot has `game+0x17cb8[slot]` set and an action-state table (`localnum < *0xb9595c`); if not, `0x27e070` leaves its buttons alone (option 2 still works).
- The analog threshold in `0x380da0` (`0x93b424`).
- `+0x24`, `+0x28`, `+0x84` are not identified.
- The pre-frame copy (slot 5) indexes players by id 0..7, not through `m_clientPlayerID`.

## RVA table

| Name | RVA | Evidence | Status |
|---|---|---|---|
| `kexTurokGame::Responder` | `0x248b20` | vtable slot 9; routes events by user `+4` | candidate |
| `kexTurokGame::PreFrame` (slot 5) | `0x244a30` | copies `players[i]` cmd to `+0x88`, clears `cmd[i]` | candidate |
| `PlayerCmd_BuildButtons(cmd, localnum)` | `0x27e070` | only caller Tick `0x247a9f`; ORs `1<<id` into `+0x50` for ids 0..11 | candidate |
| `PlayerCmd_Mouse(cmd, localnum)` | `0x27c860` | drains queue `0xbc66b0`+n·0x20; writes `+0xc..+0x18` | candidate |
| `PlayerCmd_Gamepad(cmd, localnum)` | `0x27d0d0` | drains `0xbc67b0`, `0xbc68b0`; writes `+0x14..+0x48` | candidate |
| `PlayerCmd_MoveAxes(cmd)` | `0x27de70` | dead zone on `+0x34/+0x38` -> `+0x30/+0x2c` | candidate |
| `PlayerCmd_ctor` | `0x27c820` | `eh_vector_constructor_iterator(0xbc69b0, 0x88, 8)` at `0x15632` | candidate |
| `SendLocalPlayerInput` (net client) | `0x272d60` | called by Tick `0x247b5a`; writes `cmd+0x50`, `+0x2c`, `+0x30` | candidate |
| `AddAction` | `0x6dfc0` | `{u8 id; kexStr name}`; grows `*0xb95968` and each user's `+0xab48` | candidate |
| `kexTurokGame::GetPlayer(id)` (vtable `+0x1a0`) | `0x246af0` | asserts `id < MAX_PLAYERS`; `game+0x14228+id·0x3a8` | candidate |
| `kexTurokGame::SetClientPlayerID(localnum, id)` | `0x2460b0` | writes `game+0x17ca8[localnum]` and `game+0x141e8[localnum]` | candidate |
| `kexTurokGame::SetLocalInputActive(localnum, b)` | `0x2462a0` | writes `game+0x17cb8[localnum]` | candidate |
| `kexTurokGame::IsLocalInputActive(localnum)` (vtable `+0x148`) | `0x246330` | reads `game+0x17cb8[localnum]` | candidate |
| `kexTurokGame::GetLocalPlayer(localnum)` (vtable `+0x178`) | `0x246590` | `&players[game+0x17ca8[localnum]]` | candidate |
| `kexTurokGame::GetClientPlayerID(localnum)` (vtable `+0x180`) | `0x246680` | returns `game+0x17ca8[localnum]` | candidate |
| `PlayerGround_Move(puppet, player)` | `0x380da0` | reads `+0x2c`, `+0x30`, bits 2..5 | candidate |
| `PlayerPuppet_Look(puppet, player)` | `0x385c50` | adds `+0x14`/`+0x18` to puppet `+0x38`/`+0x3c`; `playerPuppet.cpp` | candidate |
| `playerGroundState` tick | `0x3817b0` | `playerGroundState.cpp`; calls jump `0x380ae0`, look, move, crouch `0x3816c0` | candidate |
| `kPlayer::Buttons` / `ButtonHeldTime` | `0x282bc0` / `0x293740` | script registration `0x29ed78`/`0x29edc9` | candidate |
| `weapnext` / `weapprev` / `weaponslot` / `weapon` handlers | `0x2595a0` / `0x259910` / `0x259b40` / `0x259210` | `commands.tsv`; read `g_cmdSystem+0x1002c` | candidate |
| `cmd[8]` (static) | `.data` `0xbc69b0` | stride 0x88; Tick `0x247a88` | candidate |
| `game+0x141e8` | `.data` `0xbb7cc8` | `kexPlayer *` per localnum | candidate |
| `game+0x14228` | `.data` `0xbb7d08` | `players[16]`, stride 0x3a8 | candidate |
| `game+0x17ca8` / `+0x17cb8` | `.data` `0xbbb788` / `0xbbb798` | `m_clientPlayerID[8]` / input-active[8] | candidate |
| Per-user action tables | `.data` `0xb95950` (count `0xb9595c`) | `0x6e660`; state at `+0xab48`, stride 0xc | candidate |
| `g_cmdSystem+0x1002c` | | issuing local user; set from `Cmd_ExecuteText` `r8d` (`0x152640`) | candidate |
