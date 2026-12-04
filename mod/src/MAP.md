# Source map (where to look first)

Every header starts with what the module does and the facts it rests on; this page says which module owns which
player-facing behaviour, so a bug report leads to one file.

## Keys -> behaviour (mod.cpp `Tick`, mod thread ~60 Hz)

| Key | Goes to | Notes |
|---|---|---|
| PageDown / PageUp | `scanner::NextCategory` | views: Actions (prompts) / Places / People / Objects |
| Tab / Shift+Tab | `preconstruct::Next` > `analysis::NextMarker` > `scanner::Select` | first active mode wins |
| B | `scanner::WalkToSelected` (people: follow mode) / cancel walk, search, steer, follow | |
| M | `scanner::FaceSelected` | |
| O | `screens::ReviewObjectives` | holds RMB 3 s: the game's objectives view (objectives, countdown) is read; also kept in the Objectives buffer |
| Enter | preconstruct > analysis view > Kara markers > repeat choices > chosen item (`scanner::FocusSelected`) > `prompts::PerformCurrent` | logs `keys: Enter (...)` with the state that decided |
| Backspace | `preconstruct::Rewind` / leave a selection view | |
| Arrows | a mouse-direction prompt in that direction | Ctrl+arrows: review buffers (`history`) |
| W A S D | game movement; cancels walk / search / follow | |
| 1-4 | game keys (choices) | |
| F1 | `help::HandleKeys` (first in `Tick`) | browsable help for the current mode (preconstruct > reconstruct > analysis > choice > menu > explore); while open, Up/Down/Home/End read, F1/Escape/Enter close, and `difilter::SetModal` hides those keys from the game |

Menus (`screens::MenuOpen`): every key goes to the game; the mod only speaks focus.

## Features (features/)

- `settings`: the "Detroit Access" page in the game's Options (rule 18): the game's own controls created through
  AS3 CreateObject, values in dbh_access\settings.txt, applied at once. Settings so far: timed actions, investigation time (assists).
- `assists`: opt-in assists (rule 22): timed actions (engine clock slowed while a QTE / timed choice is drawn);
  investigation time (a partner's last agenda stage held through sequences::SetHold, the movie update hook).
- `help`: F1 help list, one context per play mode / screen (texts `help_<context>` in lang/, entries split on '|').
- `prompts` (largest): GLOBAL_ACTION_01 prompts: spoken text, input kind, Enter's perform, focus search (walk
  around a target until its prompt shows), door detour (`OpenDoorLocked` / `OnPathError`), Actions view entries.
- `gesture`: performs a prompt's input (drag, rotation, hold, mash, key) on its own thread.
- `scanner`: entity lists by category, PropName filter (props in the CHARACTER class), zone noise filter, objective
  helper (`QueueObjective` / `SuggestFor`, hints in scenes/hints.txt), follow mode (`FollowTick`).
- `autowalk`: engine navmesh go-to; approach points (2 rings) when no path; storey retries; quiet walks.
- `facing`: camera turns and straight-line steering (fallback when no path).
- `trail`: breadcrumbs, retrace the way back when no path.
- `rooms`: room / door planner (room script zones sampled with the engine's shape sampler; door point pairs A/B join
  the rooms on their two sides; shortest walk); the door detour follows its route. Dev: `rooms`, `plan x y z`, `zones`.
- `choices`: MP_TEXTBLOCK_01 choice lists, timers, defaults; stops walks when a choice is shown.
- `analysis`: Connor's scan / clue analysis, selection views (graffiti symbols), Kara's markers.
- `preconstruct`: Markus' route preview timeline.
- `screens`: menus, HUD text watcher (objectives, tutorials, gauges; running percentages throttled).
- `scenes`: audio descriptions (anchors: subtitles, objectives, SEQ:, VID:, @chapter), objective -> helper.
- `control`: "You're in control" chime + line when the gameplay camera takes the view back after a cinematic
  camera (1 s) or a level load (10 s); world::CinematicCameraLayers reads the engine's camera director. Also
  cancels a running walk once a scene has held the camera and the player's input for 1 s.
- `subtitles`: subtitle history (not spoken by default), tutorial key names, last tutorial loc key (screens speaks
  `tuto_<key>` mod strings instead of mouse tutorials).

## Game layer (game/)

`world` (entities, poses, interactions, zones; dev `players`), `uiframe` (per-movie frame callbacks, movie
affinity), `gfx` (Scaleform values), `as3bridge` + `abc` (AS3 patch -> DBHA_* callbacks), `loc` (game's own
translations at runtime), `sequences` (cinematic clip events, live movie update: timer-stage hold), `selection` (selection-view locators),
`objectives`, `gcwatch` (AS3 GC guard).

## Core (core/)

`speech` (Prism, one thread), `text` (mod strings per language, plural categories, markup cleanup), `history`
(review buffers), `input`, `difilter` (keeps the mod's keys from the game), `audio` (cues), `hooks`, `log`,
`crash`, `devflags`, `buildgate`.

## Data the mod reads (deployed to dbh_access/)

`lang/<CODE>.txt` (strings), `scenes/<CODE>.txt` (descriptions), `scenes/anchors.txt` + `objectives.txt`
(generated by tools/scenes.py), `scenes/hints.txt` (objective -> place). Checks: `python -I tools/validate_lang.py`. Story coverage (played / described / never seen):
`python -I tools/coverage.py` -> COVERAGE.md.

## Editing sources

Files keep the line endings the repo stores them with (`git ls-files --eol`: most are LF, analysis.cpp /
prompts.cpp / scanner.cpp CRLF). Edit scripts must read and write bytes (or newline='') and restore the original
ending; sed inserts LF lines into CRLF files.
