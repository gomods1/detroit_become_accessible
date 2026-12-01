# CUES

Every audio cue the mod plays (playbook START_HERE 13.7, rule 12). Engine: `mod/src/core/audio.cpp` (own miniaudio
stream, 48 kHz, cues synthesised in code; table `kCues`). Families have a volume (`audio::SetFamily`), there is a
master volume and a silence switch, but **no player setting reaches them yet** (no mod settings screen: ROADMAP M6b).

## Mapping (one for the whole mod; DBH is 3D)

Positions are listener-relative metres (x right, y ahead, z up), relative to the player's character.

| Parameter | Means | Implementation |
|---|---|---|
| Pan | horizontal direction of the thing | equal-power, `sin(azimuth)` |
| Pitch | height relative to the player (3D game: pitch = height, not closeness) | +-4 semitones per 5 m |
| Low-pass "muffled" + 0.75 gain | behind (y < -0.5 m) | one-pole low-pass |
| Repetition rate (caller's interval) + gain | closeness | gain falls with distance |
| Timbre | category | wave type per cue |

Rule 21: position, never instruction. No guide pan, no dead zone.

## Cues in use

| Cue | Family | Sound (synthesised) | Where | Meaning | Status |
|---|---|---|---|---|---|
| `control` | ui | bell 784 Hz then 1175 Hz, 220 ms | features/control.cpp | the player has the character again after a cinematic or a load (with "Tienes el control.") | verified session 21 (log); sound not yet judged by the user |
| `target_on` | combat | bell 1760 Hz, 90 ms | features/analysis.cpp | selection view (graffiti symbols, Kara markers): the reticle is on a pending target | built; heard? not confirmed |
| `beacon` (voice "selection") | guidance | sine 880 Hz, 70 ms, repeating 90-790 ms | features/analysis.cpp | selection view: the pending target nearest the reticle, placed by its screen offset (left/right, higher pitch above), faster when closer | built; screen-y sign is a HYPOTHESIS |

Defined in the table but unused (ported from gta_sa): `beacon_near`, `arrive`, `path_tick`, `ped`, `hostile`, `cop`,
`vehicle`, `pickup`, `marker`, `door`, `wall`, `drop`, `danger`, `hit`, `detent`, `ui_ok`, `ui_error`.

## Open (playbook 13.7)

- Cues are synthesised in code, not rendered with genny-reloaded `.wav` files and loaded from data: switch when the
  cue set is tuned with the user, and record each genny-reloaded request here.
- No audio glossary (list of cues with preview) and no per-family settings yet.
- No positional cues for exploration (interactables, people, walls) yet: ROADMAP M4 "Positional audio cues".
- Listening session with the user: none held for DBH yet.
