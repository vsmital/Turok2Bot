# Testing

## Safety

- Split-screen or a private lobby only. Never put an experimental build into a public lobby or another person's game.
- Nothing is written into the Steam install. Close the game after each run.
- No cheat commands (`map`, `give*`, `god`, ...) without the user's consent: they disable achievements.
- Back up `%USERPROFILE%\Saved Games\Nightdive Studios\Turok 2 - Seeds of Evil\saves\` before the first run of a new milestone: the game writes there on exit.

## Static checks

```sh
python tools/check-docs.py
```

Documentation-only changes need only this.

## Runtime runs

Each run states the build (`vendor/current`), the scenario, and keeps:

- `kexengine.log` from `%USERPROFILE%\Saved Games\Nightdive Studios\Turok 2 - Seeds of Evil\`, copied out right after the game closes (the next start overwrites it);
- our log, `%LOCALAPPDATA%\turok2bot\turok2bot.log`;
- a screenshot when the result is visual.

Reach a map without cheats: Multiplayer > (Continue) > New Lobby > `local` > Start Game. The game window may start hidden behind others; restore it before driving it.

Results go into the milestone's report under `implementation/reports/`. The `game-runner` subagent follows this procedure.
