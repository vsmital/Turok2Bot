# Bots

## Decisions (2026-12-07)

- **A bot is a local split-screen player.** It joins through the engine's own `addlocalplayer` path and is driven only by the input a local player's controller would produce. No bot-only game rules, no writing to actors' state.
- **No viewport, no HUD** for bot players; the host keeps a full-screen view.
- **Navigation from the engine's pathfinder.** Routes come from the same pathfinder `kexEnemyAIComponent` uses, over the level's sectors and regions. No generated or shipped navigation files unless the pathfinder proves unfit.
- **Deathmatch first**, on the 15 multiplayer levels; other modes later ([roadmap](../roadmap.md)).
- **Bots run on the host only.** Clients see them as ordinary players.

## Open questions

1. `MAX_LOCALPLAYERS` value, and whether it bounds bots per host below `sv_maxplayers`.
2. Whether extra local players can join a hosted LAN or online game. In an offline `local` lobby, `addlocalplayer` mid-match joins one with no sign-in prompt and no new viewport, and it spawns and moves on synthesized input (2026-12-07, [players](../engine/players.md#player-tick-host)); in a hosted LAN game it adds a lobby entry but no player, and remote clients are never told of host-local players (2026-12-08, [players](../engine/players.md#split-screen-players-in-network-games)); the host now joins and announces bots itself; what a client sees is open. If they cannot join hosted games, the fallback is fake network clients (roadmap M2 P5).
3. Where each local player's input is read per frame, and in what form (SDL gamepad state, bound actions, a command struct).
4. Whether the pathfinder answers point-to-point queries for an arbitrary actor, or only through an AI component.
5. Bot skins. Names: bots are `bot-<slot>` through the sign-in service's user-name slot ([players](../engine/players.md#joining)).
