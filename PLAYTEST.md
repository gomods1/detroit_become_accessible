# PLAYTEST

Coverage map and edge-case matrix (START_HERE 17.2, 17.4). What exists is in `SCREENS.md`; story coverage
(chapters played, cinematics described) is in `COVERAGE.md` (`python -I tools/coverage.py`); the log of every play
session is in `STATUS.md` (one section per session). A row is covered when it has a screenshot, a speech-log excerpt
and a verdict: write the session number where those are.

Harness (`tools/playtest/`): `restart.ps1` / `load_checkpoint.sh` (reset), `keys.py` (hands, scancodes, refuses
when the game is not in front), `shot.py` / `capture.py` (eyes), the mod log `Spoke:` lines (ears), `bot.py` and
`route_*.sh` (replayable routes), dev channel `dev_cmd.txt` (state probes; dev builds only). Saves: `saves/`.
The harness must run in the user's desktop session (CLAUDE.md pitfall: a session-0 shell cannot drive the game).

## Blindfold chain (17.5)

| Chunk | Blindfold run | Session |
|---|---|---|
| Launch, privacy, first boot, main menu | yes | 2-3 |
| 01C The Hostage | scripted route only (before descriptions and the current keys) | 2 |
| 01KB, 01MB, 02C, 02K, 02M, 03C, 03K, 03M, 05M, 05C (one branch), 06MA, 05K (reset branch), 06CA, 06MB, 06CB | played to the end with mod keys (see COVERAGE.md / tools/played.txt) | 3-19 |
| 04K | motel part only | 9 |
| 07K onward (07K, 07M, 08C, 08K, 08M, 09C, 10M, 11C, 12C, crossroads, battle for Detroit, epilogues) | not played | - |

## Edge-case matrix

| Case | Status | Evidence / next |
|---|---|---|
| New game from the main menu | done | session 2-3 |
| Load: CONTINUAR, chapter select checkpoint | done | sessions 15-22 (checkpoint state kept, session 22) |
| Chapter end: flowchart, percentages | partial | statistics (Tab) not spoken |
| Failure: MISIÓN FALLIDA, character death, timer runs out | partial | 01C failure (2), 05K timer (17), 06CB failures (22) |
| Quit to menu mid-chapter, reload | not tested | |
| Pause menu over every mode (analysis, QTE, choice, reconstruction) | not tested | |
| Timed prompts arriving while reading a buffer or the F1 help | not tested | help built 2026-12-01 |
| Bursts: QTE chains, many objectives at once | partial | 02K fight, 06CB chain |
| Long idle (nothing spoken that should be) | partial | "control is back" cue (21), silent objectives (22) |
| Alt-tab / focus loss (game pauses when not in front) | partial | known: game time stops; mod keys only when in front |
| Every language: smoke pass in game | not tested | SPA only so far |
| Screen reader not running / started after the game | not tested | dev runs are speech_log_only |
| NVDA restarted mid-session | not tested | |
| Started through Steam with the mod installed | partial | dev loop uses both; check per milestone with the user |
| Saves loadable after removing the mod | not tested | the mod writes nothing into saves (to confirm) |
| Crash or hang during a mod mode; recovery on relaunch | partial | AS3 GC crash fixed (30/30 loads, session 10) |
| Release build (DBHA_DEV=OFF) runs | not tested | builds (2026-12-01) |
