# Binary

## Build 22373491 (`vendor/current`)

| Field | Value |
|---|---|
| Steam app / build | 405830 / 22373491 (game version 3.0.1) |
| `Turok2.exe` SHA-256 | `a96255abd194dd7fb077e53b595261cbb28e5a4ec60c4a5ef90fdd1d106a002a` |
| PE timestamp | `0x69b0ad96` |
| Image base | `0x140000000` (ASLR: use RVAs) |
| Entry point | RVA `0xd6b310`, in `.bind` |
| CodeView | `horus_Shipping_Playfab_Steam_x64.pdb`, GUID `e8c6096c0fd5fd46be1647b38875d574`, age 1; not shipped |
| Functions | 24,979 in `.pdata` |
| Engine | KEX4, project "horus", `turok-2-ex-2.0` branch |

`python tools/peinfo.py vendor/22373491/Turok2.exe` prints all of it.

## Sections

| Section | RVA | Notes |
|---|---|---|
| `.text` | `0x1000` | Plaintext on disk (entropy 6.47, normal prologues) |
| `.rdata` | `0x81c000` | Strings, vtables, RTTI locators |
| `.data` | `0x9ed000` | RTTI type descriptors, static console-command records |
| `.pdata` | `0xce8000` | Function table |
| `.bind` | `0xd6b000` | SteamStub wrapper (entropy 7.96); the entry point runs it first |

## Imports

`SDL3.dll` (108: input, windows), `PartyWin.dll` (52: PlayFab Party voice/chat), `PlayFabMultiplayerWin.dll` (20: lobbies), `steam_api64.dll` (11), `WS2_32.dll` (20), `d3d11.dll`, `dxgi.dll`, `D3DCOMPILER_47.dll`, `XAudio2_9Redist.dll`, `WINHTTP.dll` and the usual system DLLs. AngelScript, the physics and the game are linked into the exe.

Input arrives through SDL3, so `SDL_*` imports are an alternative way into per-player input if the engine's own path proves hard (`peinfo.py --imports`).

## Notable strings

- `source\game\player\playerPuppet.cpp`, `source\game\ai\pathFinder.cpp`: source paths in asserts.
- `localnum >= 0 && localnum < MAX_LOCALPLAYERS`, `Player count ({}) is greater than MAX_LOCALPLAYERS ({})`.
- `I'm not sure what you're hoping to accomplish by starting a splitscreen game with no players.`
- `mods/`, `-basepath`, `kf_basepath`: mod and data paths.
