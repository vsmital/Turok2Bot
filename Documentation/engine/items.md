# Items

Pickups lying in a level, what they give, when they are taken and come back. All `candidate` (Ghidra and capstone reads of build 22373491, no run). Addresses in [symbols.md](symbols.md).

## Finding them

- A pickup is an actor of class `kexPickup` (`source\game\pickup.cpp`, size 0x278) or a subclass: `kexWeaponPickup`, `kexAmmoPickup`, `kexHealthPickup`, `kexLifeForcePickup`, `kexInventoryPickup`, `kexFlashLightPickup`, `kexFragTagPickup`. The class comes from the def's `className` (`defs/actors/weaponPickups.txt`, `ammo.txt`, `health.txt`, `pickups.txt`). There is no armor class.
- Walk the game object list ([ai.md](ai.md#finding-them)) and keep objects whose vtable is one of the seven pickup vtables, or whose class info chain (`vtbl[0](obj)`, `+0x20` parent) reaches `kexPickup`'s class info `.data` `0xb10090`. Origin `+0x20`, as for every actor.
- `obj+0x68` (u8, `kexGameObject`) is the removed flag: set by `Remove` (vtable slot 9, `0x221300`); every pickup method returns at once when it is set. A pickup with `+0x68` set is gone and waits to be freed.

## What it gives

Each subclass's def parser (vtable slot 11) reads the def keys into the object:

| Class | Field | Meaning |
|---|---|---|
| `kexWeaponPickup` | `+0x278` int | `pickup.weapon.definition` = weapon def index = `kexPlayer` weapon entry index ([players.md](players.md#weapons-kexplayer)) |
| | `+0x27c` int | `pickup.weapon.giveAmmo` (`giveAmmoMP` replaces it when `.data` `0xbb7c09` is non-zero) |
| `kexAmmoPickup` | `+0x278` ptr | ammo def, looked up by name (`0x27b290`); compare with the `+8` of `kexPlayer` ammo entries (`+0x1c0`, count `+0x1cc`, stride 0x10, `+0` count; def `+0` = max) or of a weapon entry's ammo pointer |
| | `+0x280` / `+0x2a8` | `pickup.ammo.definition` name (string) / `pickup.ammo.amount` |
| `kexHealthPickup` | `+0x278` int / `+0x27c` u8 | `pickup.health.amount` (0 = raise to the player def's `health`, 100) / `pickup.health.mortalwound` (cap `health`, 100; without it the cap is `player.maxHealth`, 250) |
| `kexLifeForcePickup` | `+0x278` int | `pickup.lifeforce.amount` |

Taking (vtable slot 16, `OnTouch(pickup, toucher)`; the toucher must be a `kexPuppet` without player flag `+0x230` 0x100000; the player is puppet `+0x228`):

- Weapon (`0x379890`): refused unless the def has `allowMultiplayer` in MP; if `giveAmmo` > 0 and the ammo count is below its max, adds ammo (clamped); else refused when already owned. Then sets owned (entry `+8`) and auto-selects when allowed.
- Ammo (`0x279d20`): refused when the player has no entry for the def or its count is at max; adds `amount`, clamped.
- Health (`0x379a30`): refused when puppet health `+0x70` ≥ the cap; amount 0 sets health to `health`, else adds and clamps.
- On success all call `0x278f40`: on a host sends net message 0x15 (pickup net id `+0x5c`), fires `OnPickupInRegion` and `OnTouch`, plays the sound, then `Remove`.

## Respawning

- Multiplayer items come from **generators**: placeable `kexActor`s with a `kexGeneratorComponent` (vtable `0x8a89a0`; `defs/actors/mpPickups.txt` 20008.., `generatorPickups.txt` 50001..), `maxActive 1`, `bInfiniteTotal`. A generator spawns its `singleObjectType` at its owner's origin (`0x302c40`), so the item stands where the generator is.
- A taken pickup is removed; it is not hidden. The generator's tick (`0x3020f0`) drops removed objects from its spawned list.
- Generator fields: `+0xc8` flags (0x1 infinite), `+0xcc` `generatorType` (0 single object), `+0xd0` `total`, `+0xd2` `maxActive` (s16), `+0xd4` / `+0xd8` `intervalTime1` / `intervalTime2`, `+0xdc` `singleObjectType` (s16), `+0xe0` current interval, `+0xe4` remaining, `+0xe8` spawned object pointers (capacity `+0xf4`).
- Modes on the owner's `kexModeStateComponent` (`actor+0x1b8`): `MODE_Setup` (`0x302ff0`: `+0xe0` = random between the two interval times), `MODE_WaitTick` (`0x3030b0`), `MODE_Produce` (`0x303370`), `MODE_ProduceTick`. WaitTick holds time-in-mode `ms+0x90` at 0 while the live count ≥ `maxActive`; once below, it switches to Produce when `ms+0x90` ≥ `+0xe0`. So the item reappears `+0xe0 − ms+0x90` mode-time units after it was taken (`ms+0x90` grows 0.25 per mode tick).
- WaitTick never produces for `generatorType` 0 when `.data` `0xbb7c09` is 4 or 6; when it is 5, a spawned `kexWeaponPickup` is removed at once and the generator disabled (`0x302c40`). So `0xbb7c09` holds a mode value, not only a flag; 4 is Last Turok Standing, 5 Rok Mix, 6 InstaRok ([players](players.md#instarok)).

## Touching

`Clip_ActorBoxes` (`0x216750`), part of the mover's trace, on the host only: for each actor in a touched node with `+0x68` clear, world component `+0xdc` > 0, the mover's actor flag 0x4 clear and clip flag 0x80000 not set, vertical extents overlapping, and 2D distance ≤ other `wc+0xdc` + mover `wc+0xd4`, it calls `other->vtbl[16](other, mover)` (`0x216aed`). The pickup tick (`0x278e60`) sets `wc+0xdc` = `wc+0xd4` (81.92 when the def gives none), so a player (radius 39.936) takes an item within about 122 units horizontally.

## Open

- Whether pickups placed directly in a multiplayer map (no generator) respawn.
- `kexInventoryPickup`, `kexFragTagPickup` fields and take conditions.
- The real-time length of a mode-time unit.
