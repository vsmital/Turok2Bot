# Testing

## Safety

- Split-screen or a private lobby only. Never put an experimental build into a public lobby or another person's game.
- Nothing is written into the Steam install. Close the game after each run.
- Back up `saves/` before the first run of a new milestone: the game writes there on exit.

## Static checks

```sh
python tools/check-docs.py
```

Documentation-only changes need only this.

## Runtime runs

Each run states the build (`vendor/current`), the scenario, and keeps:

- `stdout.txt` and `stderr.txt` from the install directory, copied out right after the game closes (the next start overwrites them);
- our own log (from M1);
- a screenshot when the result is visual.

Results go into the milestone's report under `implementation/reports/`. The `game-runner` subagent follows this procedure.
