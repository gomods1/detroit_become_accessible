# Detroit Access

A screen reader accessibility mod for Detroit: Become Human (PC, Steam build). It speaks the game's menus, choices,
quick-time events, objectives and exploration through your screen reader (NVDA, JAWS, or Windows speech through
Prism), and describes the cinematics. Work in progress: see STATUS.md for what has been verified.

## Install

Copy `dinput8.dll` next to `DetroitBecomeHuman.exe` and the `dbh_access` folder (mod data, `prism.dll`, languages)
into the game folder. To remove the mod, delete both. The mod writes nothing into your saves: they stay loadable
without it.

## Keys

Press F1 in the game for the keys of the screen you are on (menus, exploration, choices, analysis, reconstruction).

## Settings

Open the game's **Options** and choose **DETROIT ACCESS** (the last entry, after Controls). Up and Down change the
focused setting; it applies at once and is remembered. Escape goes back.

| Setting | Values | Default |
|---|---|---|
| More time for timed actions | Off, 1.5 times, 2 times, 3 times | Off |
| More investigation time | Off, 5 minutes, 10 minutes, 20 minutes | Off |

## Difficulty

The game's own **Casual** difficulty (Options, Difficulty) is recommended: in the game's words, simpler controls and
fewer chances to lose a character. In our tests it did not give more time for quick-time events or timed choices;
the setting below does.

## Assists (they change how the game plays; all are your choice)

- **More time for timed actions** (setting, off by default). While a quick-time event or a timed dialogue choice is
  on screen, the whole game runs 1.5, 2 or 3 times slower, voices and sounds included, until you answer or the
  action is gone. Everything else runs at normal speed.
- **More investigation time** (setting, off by default). Some investigations end when your partner loses patience
  and leaves (chapter Partners: Hank leaves the house about four minutes after the investigation starts). With this
  setting the partner's last waiting stage is held for 5, 10 or 20 more minutes of play, the same way the game holds
  it while you examine a clue up close; then it runs on as usual. Nothing else changes.
- **Walk to** (B, each time you ask): walks the character to the chosen place, person or object with the game's
  own path finding. Moving yourself (W A S D) or B again stops it.
- **Follow** (B on a person): keeps walking after that person until you stop it.
- **Face** (M): turns the camera toward the chosen thing.
- **Perform** (Enter on a prompt): the mod performs the prompt's mouse gesture (drag, turn, hold) for you; the
  timing is still yours: the mod never answers a quick-time event or a choice by itself.
- **Look around** (Enter in a look-around view): turns the camera until the view's clue is drawn, then stops; you
  choose to examine it.

The mod never solves puzzles or picks answers: it tells you what a sighted player sees and lets you decide.
