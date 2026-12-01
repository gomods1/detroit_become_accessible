# Translating the mod (template rule 19)

The mod speaks to blind players through their screen reader. Every string it speaks lives in

- `mod/lang/<CODE>.txt` — UI / feature strings (`key=text`, one per line), master `mod/lang/ENG.txt`;
- `mod/scenes/<CODE>.txt` — audio descriptions of scenes and cinematics, master `mod/scenes/ENG.txt`.

`<CODE>` is the game's language code: ENG JPN POL RUS FRE ITA GER DUT DAN FIN NOR SWE SPA POR ARA GRE CZE HUN TUR
CRO BRA MEX CHI KOR SCH (CHI = traditional Chinese, SCH = simplified, BRA = Brazilian Portuguese, MEX = Latin American
Spanish, POR = European Portuguese, SPA = Spain Spanish). `python -I tools/validate_lang.py` checks every file;
`python -I tools/validate_lang.py --missing <CODE>` lists the English lines a language still lacks (use it to
translate only what was added since the last pass, appending to the file).

## Rules

1. Translate from ENG. `SPA.txt` is a reviewed translation: use it to see how strings were adapted (it is not the
   source). Same keys, same order, same comment layout (comments may be translated).
2. Placeholders `{1}` `{2}` `{3}` are kept exactly (they may move inside the sentence). Nothing else in braces.
   `help_*` texts are lists of entries separated by `|`: keep the same number of `|` (the validator checks it).
3. The text is spoken by text-to-speech: natural spoken language, short, no abbreviations ("meters", not "m"), no
   symbols or arrows, no markup. Keyboard keys: the name of the key as usually said in that language
   (`key_*` entries and keys named inside sentences: Enter, Tab, Backspace, Page Down, Control, Shift, arrows). Letter
   keys (W A S D B M Q E F) and the game's digit keys stay as they are.
   Never mention the mouse (buttons, moving, turning it): players do every mouse action with the mod's keys
   (arrows for directions, Enter for the rest); the user ruled "Mouse is a no go" (2026-11-29).
   The mod's list of nearby things is "the scanner": use that language's word for scanner (SPA/MEX "escáner",
   never "explorador"; user, 2026-11-29).
4. Use the game's own words: `extract/loc/<CODE>.json` (dict loc key -> text; copyrighted, read only, never copy it
   into the repo) has the game's text in each language. Find the English term in `extract/loc/ENG.json`, then read
   the same key in `<CODE>.json`. Chapter titles are `GUI_MENU_CHAPTERS_<chapter>` (the `@<chapter>=` description
   lines start with the chapter's title: use the game's title in that language, in normal case, not capitals).
   Character names as the game spells them. Search with `PYTHONIOENCODING=utf-8 python -I -c ...` (the console
   is cp1252 otherwise).
5. Plurals: `<key>_1` is used when the count is exactly 1. For RUS, POL, CZE, CRO, ARA the mod also picks CLDR
   category variants when present (core/text.cpp `PluralCategory`): RUS `_one` (n%10=1, n%100!=11), `_few`
   (n%10 in 2..4, n%100 not in 12..14), `_many` (the rest); POL `_few` (same as RUS), `_many` (rest, n != 1);
   CZE `_few` (2..4), base for the rest; CRO `_one` (n%10=1, n%100!=11), `_few` (as RUS), base for the rest;
   ARA `_zero`, `_two`, `_few` (n%100 in 3..10), `_many` (n%100 in 11..99), base for the rest. Add the variants the
   grammar needs, right after the base key, for the keys that take a count: distance_m, walk_short,
   analysis_start, select_view, marker_count, prec_routes, flow_unlocked (count {1}, list {2}), minutes,
   seconds. Languages without plural inflection after numerals (JPN KOR CHI SCH TUR HUN) can make `_1` equal to the base form.
6. Scene descriptions are observed facts: translate faithfully, add nothing, drop nothing. Keys contain `*`, `@`,
   `SEQ:`, `VID:` and `[chapter]` lines: copy them exactly.
7. Files are UTF-8 without BOM, LF line endings.
