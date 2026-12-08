# Classes

From RTTI (`vendor/<build>/analysis/rtti.tsv`, `tools/rtti.py`). Only polymorphic classes appear; vtable RVAs for the ones we use are in [symbols.md](symbols.md).

## Game loops

`kexGameLoop` is the base of each top-level state: `kexTitleScreen`, `kexPlayLoop`, `kexNetworkScreen`, `kexWarpScreen`, `kexEditor`, and `kexTurokGame` (`kexGameLocal < kexGameLoop`, 74 virtuals), the game itself.

## Objects and actors

`kexObject < kex3Object < kexGameObject < kexActor`. Actor subclasses:

- `kexPuppet`: the player's body (`player.txt` def: `className "kexPuppet"`). `kexPlayer` is not polymorphic and has no RTTI; the script API calls it `kPlayer`, with `kPuppet @Actor()`.
- `kexPlayerWeapon`: the first-person weapon.
- `kexPickup` and its subclasses (`kexAmmoPickup`, `kexHealthPickup`, `kexWeaponPickup`, `kexInventoryPickup`, `kexLifeForcePickup`, `kexFlashLightPickup`, `kexFragTagPickup`).
- Editor-only: `kexEditorObject`, `kexActorObject`, `kexRegionObject`, `kexStaticMeshObject`, `kexVertexObject`.

`kexParticle`, `kexTrail`, `kexScreenShakeEmitter` are game objects, not actors.

## Components

All `kexComponent < kex3Object < kexObject`, attached to actors through `Begin_Component` blocks in the defs:

| Component | Relevance |
|---|---|
| `kexEnemyAIComponent` | Enemy AI; uses the pathfinder. Model for bot navigation |
| `kexPathComponent` | Path following |
| `kexMovementComponent` | Mass, gravity, friction (player: mass 30.72, gravity 0.6) |
| `kexWorldComponent` | Collision cylinder (player: radius 39.936, wall radius 33.8, height 92.16) |
| `kexPlayerSpringBobComponent`, `kexAnimTrackComponent`, `kexRenderMeshComponent` | Player view and model |
| others | `kexScriptComponent`, `kexEventLinkComponent`, `kexGeneratorComponent`, `kexPlatformComponent`, `kexRidingComponent`, `kexThrowableComponent`, `kexModeStateComponent`, lights, sound, sprites, static meshes, morphers |

## Game modes

`kexGameMode` (40 virtuals) with `kexGameModeSP` and `kexGameModeNetwork`; network modes: `kexGameModeDM`, `kexGameModeTDM`, `kexGameModeFragTag`, `kexGameModeLMS`, `kexGameModeInstaGib`, `kexGameModeSurvival`, `kexGameModeRNG`. `sv_gamemode` 5 Rok Mix is `kexGameModeRNG`, 6 Insta Rok `kexGameModeInstaGib`, 7 Raptor Fest `kexGameModeSurvival` (candidate, [players.md](players.md#instarok)).

## Lobbies

`kexMultiplayerLobbyDriver` with three drivers: `playfabLobbyDriver` (online), `lanLobbyDriver`, `localLobbyDriver`. Players: `kexMultiplayerDefs::lobbyPlayer_s` with `playfabLobbyPlayer`, `udpLobbyPlayer`, `udpsubLobbyPlayer`. The LAN driver is the test bed for networked bots.
