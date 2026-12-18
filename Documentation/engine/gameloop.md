# Game loop

Build 22373491. How the engine drives a frame, which `kexGameLoop` runs during a map, and where an injected DLL can run per-frame code. All entries `candidate`.

## Call chain (main thread)

`kexPlatformApp::Main` (`0x188500`, string `"void __cdecl kexPlatformApp::Main(void)"`) calls `engine->vfunc[1]`, logs `Running game session`, then `engine->vfunc[3]` = `kexEngineLocal::Run` (`0x7f3c0`), the endless frame loop. `engine` is the static `kexEngineLocal` at `.data` `0xb96470`; `game` is the static `kexTurokGame` at `0xba3ae0`.

Per iteration of `Run`:

1. `FUN_7c1e0`: each pending input event goes to `game->vfunc[9]` (`+0x48`).
2. `game->vfunc[5]` (`+0x28`, `0x244a30`), once per frame.
3. `FUN_7cc30(engine, tics)`: `tics = [engine+0x88]` times `FUN_7c850` -> `game->vfunc[4]` (`+0x20`, Tick); then `game->vfunc[6]` (`+0x30`, Draw) once.

Before the loop, `Run` calls `game->vfunc[2]` (`+0x10`, Init) once and exits if `game->vfunc[10]` (`+0x50`) is true.

## kexGameLoop virtuals

Slots compared across the six subclasses (`0x2a0f0` is an empty `void`, `0x276d0`/`0x2a100` return 0):

| Slot | Offset | Role | Evidence |
|---|---|---|---|
| 0 | `0x00` | scalar deleting destructor | `kexPlayLoop` `0x2804d0` frees `0x30` bytes |
| 1 | `0x08` | unused in loops | empty everywhere but `kexNetworkScreen`, `kexTurokGame` |
| 2 | `0x10` | Start | Title `0x2a8a50` loads `gfx/turok2Logo.png`; switch calls it on the new loop |
| 3 | `0x18` | Stop | switch calls it on the old loop before deleting it |
| 4 | `0x20` | Tick (per tic) | `kexTurokGame` Tick calls `loop->vfunc[4]()` |
| 5 | `0x28` | (empty in all loops) | |
| 6 | `0x30` | Draw | PlayLoop `0x280c40` asserts `g_pRenderWorld`, `GameState() == GS_LEVEL` |
| 7 | `0x38` | Paused tick | `kexTurokGame` Tick calls it instead of slot 4 while paused |
| 9 | `0x48` | Responder (event) -> bool | PlayLoop `0x281b10` forwards the event to UI objects |
| 8, 10-12 | | stubs | |

`kexTurokGame` (`kexGameLocal < kexGameLoop`) reuses slots 0-12 for itself: slot 2 Init, 4 Tick (`0x247700`), 5 pre-frame (`0x244a30`), 6 Draw (`0x2480f0`), 9 Responder (`0x248b20`).

## Current loop

- `game+0x141d8` (`.data` `0xbb7cb8`): current `kexGameLoop *`. `game+0x141d0` (`0xbb7cb0`) is an embedded do-nothing `kexGameLoop` used as the default.
- `game+0xc` current state, `game+0xd` requested state; Tick (`0x2477a0`) calls `SetGameLoop` (`0x247290`) when one is requested: old `->Stop()`, delete if heap-owned (`game+0x1fe80`), `new` the next, `->Start()`. States: 1 `kexTitleScreen`, 2 `kexPlayLoop` (`new(0x30)`), 3/4 default loop, 5 `kexWarpScreen`, 6 `kexNetworkScreen`, 7 `kexEditor`.
- A map is played under `kexPlayLoop`; its Tick also handles the quick-save/quick-load keys and prints `hud_ql_in_netgame` in network games, so net games use it too.

## Per-tic gating in `kexTurokGame::Tick` (`0x247700`)

`if (!game[+0x14128] && !saveMgr->vfunc[19]()) loop->vfunc[4](); else loop->vfunc[7]();`

- `game+0x14128` (`0xbb7c08`): set to 1 by `kexPlayLoop::Tick` when it opens `kexUIInGameMenuInstance` (pause menu); then only slot 7 runs (`kexPlayLoop` `0x281b00`: UI tick only).
- `saveMgr` is the `kexSaveManagerLocal` at `0xb10170`; slot 19 is `0x289fe0` (reads a cvar; meaning open).
- `kexPlayLoop::Tick` (`0x281710`) does nothing while `game->vfunc[71]()` (`game+0x1fe81`, set during a loop switch) is true. Otherwise it ticks the world, and adds `game->vfunc[70]()` (float `game+0x1fe4c`, the time scale) to `this+0xc`; `this+8 = (int)this+0xc` is the level's tic counter.

## Hook points

| Option | Where | Prototype | Runs |
|---|---|---|---|
| A (recommended for "during a map") | `kexPlayLoop` vtable slot 4: `.rdata` `0x89f868`, original `0x281710` | `void __fastcall(kexPlayLoop *this)`; no time argument | every tic while a map is played and not paused; not in title/menus/lobby |
| B | `kexTurokGame` vtable slot 4: `.rdata` `0x89c818`, original `0x247700` | `void __fastcall(kexTurokGame *this)` (`this` = image+`0xba3ae0`) | every tic in every state, including title and pause |
| B' | copy `kexTurokGame`'s vtable (74 slots plus the COL pointer at `-8`) into our memory, change slot 4, write its address to the vptr at `.data` `0xba3ae0` | as B | as B; no `VirtualProtect`, since `.data` is writable |

`kexPlayLoop` objects are `new`ed at each switch, so a vptr swap on them would have to be redone after every map load; patch the shared `.rdata` vtable (needs `VirtualProtect`) or use B/B' and check `*(void **)(game+0x141d8)`'s vptr == image+`0x89f848` for "in a map".

## Logging

- `GetLog()` (`0x158900`) returns the static `kexLogImpl` (`0xc97be0`, vtable `0x883f80`).
- `log->vfunc[4]` (`0x1585d0`): `bool(kexLog *, const srcloc_t *{file, func, signature, int line}, const logCategory_t *, int level, const strview_t *{const char *, size_t len})`; category `0x9fee90` ("kex"), level 3 for `Running game session`. Not printf-style; the text is preformatted.
- `{}` strings are formatted at compile time by fmt v10 (`fmt::v10::detail::iterator_buffer`) into a static 4 KB buffer (`0xc66ec0`), then printed by `app->vfunc[44]` (`+0x160`, `0x1849d0`): `void(kexPlatformApp *, const char *)`, `app` = static at `0xb05ec0` (`kexPlatformAppSDLWindows`). Example: `Cmd_TestSplitscreen` -> `0x250660`. We must format ourselves and pass the finished string.

## Open

- That `kexPlatformApp::Main` runs on the process's main thread (WinMain caller not traced).
- The tic rate (`engine+0x88` tics per frame) and whether a frame without tics happens.
- Whether network games ever set `game+0x14128` (the pause condition also tests `0xba2a39`); `kexSaveManagerLocal` slot 19's meaning.
- Engine slots 1 and 3 of `kexTurokGame` (`0x241b60`, `0x244670`) are unnamed.

Addresses and their status: [symbols.md](symbols.md).
