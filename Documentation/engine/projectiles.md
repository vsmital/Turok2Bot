# Projectiles

Build 22373491. How weapon shots fly, for bots that lead moving targets. All entries `candidate` (defs read as data, Ghidra reads, no run yet). Addresses are in [symbols.md](symbols.md).

## No hitscan

Every weapon in the multiplayer list fires a **particle** (`kexParticle`, vtable `0x898748`) that moves each tic and collides on the way; none traces instantly. The particle type comes from the weapon def's `projectileParticle` ([players.md](players.md#weapons-kexplayer)), from a float argument of the fire event in the weapon's `.anim` (each weapon's anim holds its type id as a float, e.g. 303.0 in `Weapon_Plasma_Rifle_MP.anim`), or from the script's `FireProjectile("particles/<name>.particle", offset)` (Firestorm). Type ids: `kParticle_*` in `defs/common.txt`; each `particles/*.particle` in `game.kpf` names its `typeID`.

## Units

| Quantity | Unit | Evidence |
|---|---|---|
| Particle `velocity`, `velocityRandom`, `minmaxVelocity` | world units per second | Spawn `0x200c00`: speed = `velocity` + random * `velocityRandom` (def `+0x164`/`+0x168`), velocity = speed * direction (`+0x1b0`). Move `0x20ee10`: `pos += vel * ts * 0.25 / 15` per tic = `vel / 60` |
| Particle `gravity` | units/s², negative is down | `0x20ee10`: `vel.z += gravity / 15 * ts * 0.25` per tic (particle `+0x1f0` from def `+0x15c` + random `+0x160`) |
| Particle `acceleration` | adds `30 * acceleration` units/s² along the shot, until speed reaches `minmaxVelocity` | `0x20ee10`: `vel += 0.5 * ts * acceleration * dir` per tic (def `+0x17c`, cap `+0x180`) |
| Particle `airFriction` | `vel *= (1 - airFriction)^0.25` per tic | `0x20ee10` `powf` on def `+0x174` (`+0x178` in water) |
| `ts` | time scale, 1.0 outside slow motion | `game+0x1fe4c`, read by `game` vtable `+0x230` (`0x240d20`); set to 1.0 at `0x243663`, eased to `+0x1fe50` and snapped to 1.0 in `Tick` `0x247b9f` |
| Puppet velocity (movement component `+0x84`) | world units **per tic** (x60 for units/s) | Movement tick `0x30b8b0` subtracts gravity `+0x6c` from `vel.z` per tic, unscaled, and passes `&vel` to `0x32a7b0` -> `0x219a40`, whose move target is `origin + vel` |

Script constants (registered at `0x294460`): `GAME_DELTA_TIME` 1/60, `GAME_FRAME_TIME` 0.25, `GAME_SECONDS` 1/15, `GAME_SCALE` 10.24.

## Weapons (primary fire)

| Index | Weapon | Particle (type) | Speed u/s | Gravity u/s² | Notes |
|---|---|---|---|---|---|
| 2 | Bow | `Arrow` (86) | 3072 | -1632 | not MP; script scales speed by draw time, 0.5..1.5 |
| 3 | TekBow | `Tek_Arrow` (2) | 3072 | -1632 | scaled 0.5..2.0 by draw time unless scoped |
| 4 | Pistol | `Pistol_Bullet` (5) | 30720 | 0 | |
| 5 | Magnum | `Magnum_Pistol_Bullet` (6) | 30720 | 0 | small spread |
| 8 | Shotgun | `Shotgun_Bullet` (7) | 40960 | 0 | 5 pellets, spread |
| 9 | Shredder | `Scatter_Round` (19) | 20480 | 0 | |
| 10 | PlasmaRifle | `Plasma` (9) | 25600 | 0 | |
| 11 | Firestorm | `Firestorm_Cannon` (26) | 10240 + up to 20480 | 0 | script `FireProjectile`, offset (0, 0, 6) |
| 13 | Bore | `Cerebral_Bore` (11) | 0, +611/s², cap 512 | 0 | homing controller actor (script `TurokBore`) |
| 15 | GrenadeLauncher | `Grenade` (13) | 2240 | -1840 | |
| 16 | MissileLauncher | `Scorpion_Missile` (14) | ~0, +5520/s², cap 9216 | 0 | tracking |
| 24 | Crossbow_MP | `Multiplayer4` (298) | 12288 | 0 | type from its anim (298.0); arrow mesh |
| 25 | Plasma_MP | `Multiplayer9` (303) | 4096 | 0 | |
| 26 | Rocket_MP | `Multiplayer1` (295) | 2048, +12240/s², cap 7168 | 0 | |
| 27 | ChargeDart_MP | `Multiplayer2` (296) | 14336 | 0 | |
| 28 | AssaultRifle_MP | `Multiplayer11` (305) | 30720 | 0 | spread |
| 29 | Grenade_MP | `Multiplayer8` (302) | 2240 | -1840 | |
| 31 | Firestorm_MP | `Multiplayer5` (299) | 11264 + up to 4096, +9180/s², cap 15360 | 0 | script, after spin-up; one shot per 0.125 s |
| 32 | Bore_MP | `Multiplayer3` (297) | 0, +611/s², cap 716 | 0 | homing; fires only when tracking |

## Spawn point

Each emitter has a `translation` (e.g. `Multiplayer9` (4.1, 20.4, -2.5), `Multiplayer4` (7.2, 5.1, -7.7)) and a `direction` with +y forward (`{0 1 0}`; arrows `{0 1 0.05}`). These look like an offset in the shooter's view frame (x right, y forward, z up), so shots start within ~25 units of the eye; not traced in code.

## Open

- The frame of `translation` and whether the spawn origin is the eye or the puppet origin.
- `velocityRandom`'s random range (scale constant in `0x200c00` not read); emitter def `+5` adds the source velocity (`+0xfc`) at spawn: which flag it is (`bRetainVelocity` is `+4`) and the source velocity's units.
- That the bow types and Bore are not hitscan is from the defs; the Bore controller's steering speed is unread.
