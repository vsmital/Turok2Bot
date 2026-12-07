# Engine

Reverse-engineered facts about `Turok2.exe`, one topic per file. Addresses and their evidence live only in [symbols.md](symbols.md); topic files link to its entries by name.

| File | Topic |
|---|---|
| [binary.md](binary.md) | Build identity, sections, imports, DRM wrapper |
| [symbols.md](symbols.md) | Every address, offset and prototype, with evidence and status |
| [classes.md](classes.md) | Class hierarchy from RTTI: actors, game modes, components |
| [commands.md](commands.md) | Console command table and notable commands |
| [gameloop.md](gameloop.md) | Frame loop, `kexGameLoop` states, per-frame hook points, logging |
| [formats.md](formats.md) | `game.kpf`, scripts, defs, levels, map rotations |
| [input.md](input.md) | Per-player commands: actions, buttons, analog axes, where to inject |
| [players.md](players.md) | Player table, `kexPlayer`/`kexPuppet` fields, local players joining, split-screen views |
| [ai.md](ai.md) | Regions, the region pathfinder, how `kexEnemyAIComponent` follows a route |
| [items.md](items.md) | Pickups: finding them, what they give, taking, generator respawn |
| [projectiles.md](projectiles.md) | Weapon shots: particle speeds, gravity, units of particle and puppet velocity |

Topic files still to come, as the [roadmap](../roadmap.md) reaches them: `network.md` (game modes, replication, lobbies).

## Status

- `confirmed`: proven by disassembly read end to end, or by our code using it in a run.
- `candidate`: found by a scan or a partial read; never used by code until confirmed.
