# Documentation

| Topic | File |
|---|---|
| Setup, build, run | [getting_started.md](getting_started.md) |
| Milestones and lots | [roadmap.md](roadmap.md) |
| Runtime tests and their safety rules | [testing.md](testing.md) |
| Logs, crash dumps, console | [debugging.md](debugging.md) |
| Decisions per subsystem | [contracts/](contracts/readme.md) |
| Reverse-engineered engine facts | [engine/](engine/readme.md) |
| Dated results and evidence | [implementation/reports/](implementation/reports/) |

## Where things go

| Content | Location |
|---|---|
| An address, offset, struct or prototype | [engine/symbols.md](engine/symbols.md), with evidence and status |
| How a subsystem behaves (input, players, AI) | a topic file under [engine/](engine/readme.md) |
| What we decided and why, open questions | the subsystem's contract |
| What a run or an analysis showed on a date | a report under `implementation/reports/` |
| Future work | [roadmap.md](roadmap.md) only |

Write short: command first, explanation only where needed. Link to the one maintained description instead of repeating it. Filenames are lowercase. Reports keep their dated scope; maintained files are kept current.
