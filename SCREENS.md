# SCREENS

This is the inventory of every screen (table 1) and every play mode (table 2) in Detroit: Become Human, with what the mod
covers in each (template rules 2 and 12, section 6). Status values:
- **verified**: the row's core was used in the running game with the mod's speech. The session and date come from
  STATUS.md / ROADMAP.md. Notes in the cell are follow-ups.
- **partial**: some of the row is verified. The rest is missing, failing or unverified.
- **built-not-verified**: code exists, often the generic menu or HUD reader, but nobody has checked the row in game.
- **missing**: nothing is built, or the screen was never seen.

**The mod is not done while any row is below verified.** Help context: since 2026-12-01 F1 opens a list per context
(features/help.cpp: explore, choice, analysis, reconstruct, preconstruct, menu; built, not verified in game); rows
still saying "none yet" have no context of their own and get the nearest one (menus: "menu", play: "explore"). Movie names are Scaleform document classes (extract/as3). "Data only"
means the movie is in the game files but STATUS.md never mentions it. Story coverage (what was played, what is
described, which sequences were never seen) is in [COVERAGE.md](COVERAGE.md).

Generic coverage, used where a row says "generic":
- Menus (any `MENU_*` movie), handled by features/screens:
  - the focused component as "label, value", and value changes;
  - the screen's own text when it opens, with button hints dropped;
  - QDPopup title and message.
  - While a menu is open, every key goes to the game.
- Every other movie: the HUD watcher reads new text once it stops changing.

Session dates: s2 2026-11-25; s3-s4 2026-11-27; s5 2026-11-27/28 (s5b = its second half); s6-s12 2026-11-28; s13-s18 2026-11-29; s19-s20 2026-11-30;
s21-s22 2026-12-01.

## Screens

| Screen (label / movie) | A sighted player perceives | Mod coverage | Help | Status |
|---|---|---|---|---|
| Win32 "Failed to read" box (unreadable Options save) | Native error message box | None (standard Win32; not checked with NVDA) | none yet | missing |
| Legal notices - MENU_LEGAL_01 (data only) | Not observed | None | none yet | missing |
| Privacy policy - GLOBAL_PRIVACYPOLICY_01 | Policy text; VER POLÍTICA DE PRIVACIDAD / ACEPTAR Y CONTINUAR | Text on show, focused button | none yet | verified s2; on first show the text is read in English |
| Shader compilation (movie unknown) | Progress %, CyberLife android advert text | Nothing spoken | none yet | missing |
| First boot - MENU_FIRST_BOOT | Voice / text language, subtitles, subtitle size, brightness slider + hint, difficulty + description | Focus "label, value", value changes, descriptions; Enter continues | none yet | verified s2 |
| Title / "press any key" | Not recorded in STATUS | None | none yet | missing |
| Main menu - MENU_MAIN_01 | CONTINUAR / NUEVA HISTORIA / CAPÍTULOS (disabled until the prologue is done) / OPCIONES / EXTRAS / VOLVER AL ESCRITORIO; Chloe talking on screen | Focused item; labels set the mod language; Chloe's lines (X5002X_MAINMENU_*) fire the main-menu description | none yet | verified s2 (menu), s5 (description) |
| Chloe interludes (main menu) | Chloe's lines between chapters; questions / choices not observed | Description anchor on her lines only | none yet | missing (ROADMAP M3) |
| Quit / New story popups - QDPopup | Question + buttons | Title + message, focused button | none yet | verified s2 |
| New story difficulty (Casual / Experienced, ROADMAP M3) | Difficulty choice | Generic | none yet | built-not-verified |
| Chapters - MENU_CHAPTERS_01 | Finished chapters only; then the chapter's flowchart with checkpoints; replay popup (GUARDAR ...) | Generic on the chapter list; checkpoint "<name>, CARGAR PUNTO DE CONTROL"; Enter loads; popup read | none yet | partial: checkpoints + popup s5, GUARDAR s18; chapter list items (titles, %) never checked |
| Flowchart browse - MENU_FLOWCHART_<ch> (pause > FLOWCHART, chapter select) | Node chart: outcomes, locked / unlocked, %, legend | Arrows pan the game's cursor; only checkpoints read | none yet | missing (ROADMAP M3: list view TODO) |
| Flowchart at chapter end - MENU_FLOWCHART_<ch> | Title, %, nodes lighting up; Enter continues | "<TITLE>. N%. FINALIZADO", "N desbloqueados: <labels>"; Enter continues | none yet | verified s3 (01KB), s7 (03K, 03M); not told that Enter continues (s12) |
| Flowchart statistics (Tab) | World / friends percentages | Tab reaches the game; numbers not spoken | none yet | missing (s18) |
| Flowchart disclaimer popup | Popup text | Screen show queue | none yet | built-not-verified (s2) |
| Options - MENU_OPTIONS_PC, category list | Categories (loc: VIDEO, AUDIO, LANGUAGES, CONTROLS, ...) | "OPCIONES" + current category on open; Down in the list speaks nothing (no focus event) | none yet | partial: open s10; moving is silent |
| Options > Video | Settings, values, descriptions | Label, value, description; keep-changes popup | none yet | verified s2; popup s10 |
| Options > Audio | Settings | Generic | none yet | built-not-verified |
| Options > Languages | Voice / text language | Generic; mod strings follow the text language (heard only in SPA) | none yet | built-not-verified |
| Options > Controls (bindings, "ATAJOS") | Sensitivity, key bindings | Generic; rebinding never tried | none yet | built-not-verified |
| Options > other categories (loc also has DIFFICULTY, SUBTITLES, SOCIAL; PC set not recorded) | Settings | Generic | none yet | built-not-verified |
| Mod settings entry (rule 18) | - | None: no in-game settings screen (subtitle speech, cues) | none yet | missing |
| Extras - MENU_EXTRA_01 | GALLERY, ARTWORKS, VIDEOS, SOUNDTRACK, MAGAZINES, SURVEY, BONUS POINTS (loc) | Generic; only the way to SURVEY was used | none yet | partial (s8) |
| Extras > Gallery - MENU_GALLERY_LIST / MENU_GALLERY_MESSAGE | 3D characters: select, pan, zoom, details | Generic focus; models not described | none yet | missing |
| Extras > Artworks | Concept art images | Images not described | none yet | missing |
| Extras > Videos | Making-of videos, shorts | Generic menu; videos not described | none yet | missing |
| Extras > Soundtrack | Track list | Generic | none yet | built-not-verified |
| Extras > Magazines - MENU_MAGAZINES_LIST | Collected magazines | Generic | none yet | built-not-verified |
| Extras > bonus points shop | Price, current points, "DO YOU WANT TO BUY THIS ITEM ?" | Generic QDPopup | none yet | built-not-verified |
| CyberLife survey - MENU_SURVEY_TADIDAS + SurveyPopup (Extras, launch, end credits) | 10 questions; selected answer shown by colour; results with world % | "N de 10", question, selected answer "NO, 2 de 3"; results per question with world %; message said once | none yet | verified s7 (launch popup), s8 |
| Pause menu - MENU_PAUSE_01 | PAUSA; RESUME / FLOWCHART / OPTIONS / MAIN MENU | Title + focused item; gameplay keys off 0.7 s after it closes | none yet | partial: s2; title read the button hints (s6); the fix (s7) is not verified |
| Loading - GLOBAL_LOADING_BARPMU / GLOBAL_LOADING_01 | Progress bar | "0%" spoken (s8); its hide marks the level loaded | none yet | partial |
| Chapter intro: scene card GLOBAL_SCENE_LOCATION, @<ch>, checkpoint resume | Date / place card, opening shot | Card text; chapter title + description; checkpoint loads say "@<ch>:<state>" | none yet | verified s2, s3, s12, s14, s22 |
| Mission failed | "MISIÓN FALLIDA" card, then the flowchart | HUD watcher | none yet | verified s2 (01C), s18 (06CB) |
| Tutorials - GLOBAL_TUTORIAL_01 | Tutorial card naming keys / mouse | Text read; 15 mouse tutorials replaced by tuto_<key> lines naming mod keys | none yet | partial: objectives s15, memory video s19; preconstruction built (s17); reconstruction tutorials still name A / D + mouse (s17) |
| Relationship notice - GLOBAL_GAUGE_BENDING | Name, arrow up / down, level | "AMANDA. baja" from iState | none yet | partial: read s3 (01KB); comes as two events ("NORTH. sube", "NEUTRAL") that are not joined yet (s13) |
| Software instability notice - GLOBAL_GAUGE_BENDING | Connor's instability up / down | Same path as relationships | none yet | built-not-verified |
| Trophies / achievements | Unlock pop-up | None | none yet | missing |
| Distorted text (Kara's name, 05K) | Glitched letters becoming readable | "Texto distorsionado, legible al 30 %" (+ letters from 60 %) | none yet | verified s15 |
| Police terminal - POLICEWORKS_INTERFACE_01 (03C) | Case files typed out, paging, "scan all" hold | "ARCHIVO 2 de 6. ..." per page; scan-all prompt | none yet | verified s8 |
| Kara boot sequence - KARA_BOOT_SEQUENCE (01KA) | Boot screen text | HUD watcher | none yet | partial (s2: partly read) |
| Subtitles - GLOBAL_SUBTITLES_01 | Lines with speaker | Kept in the Subtitles buffer (Ctrl+Left / Right), not spoken; no speaker names; no setting | none yet | partial (s2) |
| Hostage success rate - HOSTAGE_MP_SUCCESSRATE (01C) | Negotiation success % | None (ROADMAP M4: probability readouts TODO) | none yet | missing |
| Gauges (data only): GLOBAL_GAUGE_SUSPICION, GLOBAL_STRESS_GAUGE, ALICE_STRESS_GAUGE, GLOBAL_GAUGE_FOLLOWERS, GLOBAL_GAUGE_VICTORY, ONTHERUN_GAUGE_RISK, THENEST_GAUGE_DISTANCE, WARHORROR_GAUGE_RISK | Meters | HUD watcher; running % in steps of 25 (built s13; seen on Zlatko's reset gauge) | none yet | built-not-verified |
| Credits - GLOBAL_CREDITS_01 / _02 | Scrolling credits | None | none yet | missing (not reached) |
| Other movies not named in STATUS: GLOBAL_PIANO_01, GLOBAL_NEWSPAPER_LAYOUT, MP_GPS_01, MP_INTERACTION_* (13), NOTLK_*, LOCKERS_*, JERICHO_HAND_JERIFROID, GLOBAL_BREAKOUTSET_01, GLOBAL_UNLOCKBREAKOUT_01, GLOBAL_WARMING_01, MP_ANALYZEHUD_01, POLICEWORKS_INTERFACE_02, MENU_DEMOPC_01 | Unknown (some may belong to chapters already played) | Generic readers would catch text only | none yet | missing |

## Play modes

| Mode | A sighted player perceives | Mod keys / speech / cues | Help | Status |
|---|---|---|---|---|
| Free exploration (scanner) | Room, people, objects, prompt icons on screen | PageDown / PageUp: Actions / Places / People / Objects; Tab / Shift+Tab: name, distance, direction, area; objective helper "Para el objetivo: X. B: ir" | none yet | partial: keys s3, helper s6; names are English developer names ("EWitness 02"); noise filtered per level (hide.txt); no positional cues (rule 21, ROADMAP M4) |
| Autowalk, doors, stairs (B, M) | Walking there | B: navmesh go-to, approach points, stairs zones, door detour, room planner, trail; B / W A S D cancel; M faces | none yet | verified s2 (14 m), s15 (stairs), s16 (rooms); doorway step-out built (s17) |
| Follow (walk with an NPC) | NPC leads the way | B on a person follows until a prompt / choice / B / W A S D / 30 s idle | none yet | verified s13 (Zlatko), s17 (06MB crew); pausing during dialogue is built, not verified |
| Leading / carrying (Alice by the hand, Carl) | Character in hand | Walks back along the player's own trail when the go-to has no path | none yet | verified s4 (01MB), s6 (02K) |
| GPS city walk (01MA) | GPS markers | "Destino GPS" places at any distance | none yet | verified s2 (119 m) |
| Parkour (06MB containers) | Climb / jump points | "Subir / Bajar / Saltar, pulsa Espacio"; numbered points walked in order | none yet | partial s17: no path between container tops, no route assist; timed ESCAPA failed |
| Interaction prompts - GLOBAL_ACTION_01 | Icon + verb + gesture near the object | Label + input as an instruction ("COGER, flecha arriba"); Enter performs; arrows for direction prompts; Actions view lists drawn and off-screen prompts | none yet | partial: s2, s3, s7, s15; unlabelled hold prompts do not say what they do (s6); stale prompts stay in Actions (s13) |
| Look hints ("mantén Q para mirar") | Look icon | Spoken; Enter holds Q | none yet | verified s6, s15 |
| Mind palace / objectives (O) - MP_TASK_LIST | Hold RMB: objectives, threats, countdown | O holds RMB 3 s and reads the view; Objectives buffer; objectives that change while hidden are spoken; "Ahora no se pueden ver los objetivos" | none yet | verified s15, s19, s22 |
| Dialogue choices - MP_TEXTBLOCK_01 | 2-4 options, keys 1-4, timer, default | "1: X. 2: Y. Con tiempo límite; por defecto: ..."; "Elegido: ..."; locked ones say "bloqueada"; Enter repeats | none yet | verified s2, s7 |
| Untimed gestures (drag, rotation, hold, composite) | Mouse gesture icon | Enter performs; arrows pick the direction | none yet | verified s2 (drag, rotation), s4 (composite holds), s11 |
| Timed QTE prompts (key, direction, mash) | Fast icons | Spoken on the first frame as an instruction ("pulsa D", "pulsa S repetidamente"); the player presses (never automatic) | none yet | partial: s5b (18 wins), s6, s17, s19, all answered by qte.py (a stand-in for the player); a human's reaction margin is not measured; distinct cues missing (ROADMAP M5) |
| Wiggle / gyro (both buttons) | Gesture icon | Implemented in gesture | none yet | built-not-verified (s2) |
| Fights / chases | QTE chains + route pairs | As QTEs; labelled pairs ("AL PASILLO, pulsa D / AL DORMITORIO, pulsa S") | none yet | partial: 02K s5b/s6, 05K chase s17, 06CB fight s19 (first prompt missed) |
| Kara's quick-thinking markers - GLOBAL_MARKER_01 | Slowed view, markers reveal moves | marker_view announcement; Enter / Tab sweep, then cycle; marker_choice when no reticle targets | none yet | built-not-verified (s5, s17) |
| Connor face scan | Scan view, profile | Enter / ESCANEAR aims + holds; profile read | none yet | verified s4 (02C) |
| Clue analysis, close-ups - MP_ANALYSE_RETICLE / MP_ANALYZEHUD_2D | Reticle, clue markers, result text | "Análisis: N pistas"; Enter aims ("Bajo el retículo. Intro lo analiza"), Enter analyses; sub-actions (MUESTRA, ANALIZAR); results read; Enter holds RECONSTRUIR | none yet | partial: s4, s20; some 02C clues offered no prompt (open); release after a 3 s full hold is built, not verified |
| Self-repair diagnosis (Markus, 03M) | Parts to check / swap | Analysis assist, Enter per part | none yet | verified s7 |
| Selection views (05M graffiti symbols) | Dark mural, hidden symbols | "Vista de búsqueda: N objetivos"; Enter aims + analyses; beacon cue; hidden-symbol sweep; counter | none yet | partial: s10, s11; the graffiti picture is not described (s19) |
| Reconstruction - MP_TIMELINE_01 | Scrub time, events | Enter scrubs to the next event ("Se ve el suceso. Intro lo analiza"), Enter analyses; Backspace leaves | none yet | verified s17, s20; tutorials still name A / D + mouse |
| Memory video - MP_TIMELINE_TRACKING (06CB) | Android memories, suspect | "Memoria de vídeo ..."; two-step Enter; found / missing read | none yet | verified s18, s22; "Salir" still read on the first frame |
| Preconstruction - MP_TIMELINE_PRECONSTRUCT | Route previews | Tab: routes (direction, distance, height); Enter previews; Backspace rewinds; failure reason read | none yet | verified s12 (05M x2), s17 (06MB) |
| Breaking the program wall - MP_WALLBREAKER_KARA01 / _MARKUS01 / _CONNOR01 | Mind palace wall | Hold Q + composite mash via Enter | none yet | partial: Kara 02K s5; Markus / Connor walls not reached |
| Timed sections (countdowns) - GLOBAL_BREAKOUT_TIMER | Clock; some timers hidden | Said when it appears ("9 minutos 59 segundos"); O re-reads it | none yet | verified s15; no periodic reminder (s15) |
| Stealth / hiding | Hide prompt, guard positions | "mantén Mayúsculas", "ESCÓNDETE: 14 segundos" spoken | none yet | partial: s17 05K Enter walked Kara out of hiding (fix built, not verified); 06MB guard decision missed |
| Magazines (in-world) | Pages, pictures | Article text read; PÁGINA / SIGUIENTE / SALIR prompts | none yet | partial: s3; pictures not described; stale PÁGINA prompt (s8) |
| Cinematics (descriptions) | Wordless action, places, faces | SEQ / VID / subtitle / objective anchored descriptions, queued; Descriptions buffer | none yet | partial: system s3, s8; 01C, 01MB, 02C, 03M have 0-1 descriptions; see COVERAGE.md |
| Videos (TV, screens; Bink) | TV channels, screens | VID:<fingerprint> descriptions | none yet | partial: s9 (05M memory); TV channels not recorded (s8) |
| Control back after a cinematic | Camera returns behind the character | Chime + "Tienes el control." | none yet | verified s21; reconstruction / QTE / preconstruction cameras unchecked |
| Named areas / room descriptions | Room looks (colours, furniture) | areas.txt: description on first entry, then name; scanner area tags | none yet | partial: 06CB only (s22); staff corridor / warehouse / hysteresis built |
| Chapters not played: 04C, 07K-12C (COVERAGE.md) | Unknown | - | none yet | missing |

## Gaps (rows below verified, worst blocker first)

1. **Unplayed chapters (04C, 07K-12C).** The game cannot be finished yet, and their modes are not inventoried.
2. **Exploration names and cues.** Scanner items are English developer names ("EWitness 02", "Qr Code 05") in every
   language, and there are no positional cues. Exploration is the core mode.
3. **Timed QTEs, fights, Kara's markers.**
   - Spoken in time, but the only proof is the qte.py stand-in. No distinct cues.
   - Markers are not verified, and a fight in 06CB missed its first prompt.
4. **Investigation perception.**
   - The 05M graffiti picture, the 06CB ghost heading and warehouse blood trail, and witness names are trial and
     error (s19-s22).
   - Some 02C clues offered no prompt.
5. **Cinematic description debt.** 01C, 01MB, 02C and 03M have 0-1 descriptions, and captured chapters have gaps
   (COVERAGE.md). TV videos are not recorded.
6. **First-launch silence.** Shader compilation, the title / "press any key" screen, legal notices and the Win32 error
   box are not covered.
7. **Options.** Moving in the category list is silent (s10). Audio / Languages / Controls are not checked, and there
   is no mod settings entry (rule 18).
8. **Stealth / hiding.** The fix for Enter walking out of hiding is not verified, and the 06MB guard decision was
   missed.
9. **Interaction prompts.** Unlabelled hold prompts, stale Actions entries.
10. **Parkour.** There is no route assist, and the timed escape failed.
11. **Tutorials still naming the mouse** (reconstruction). Replacement texts for preconstruction are not verified.
12. **Notifications.**
    - Relationship notices are split into two events.
    - Software instability is not verified.
    - Trophies are missing.
13. **Flowchart.**
    - Browsing nodes is missing.
    - Statistics (Tab) are missing.
    - Chapter select doesn't read the chapter list.
    - At chapter end, the player isn't told that Enter continues.
    - The disclaimer popup is not verified.
14. **Pause title / loading.** The pause menu title fix is not verified, and loading speaks "0%".
15. **Partial modes.** Magazines (pictures, stale prompt), Kara boot text, subtitles (speaker names, no toggle),
    the program walls of Markus / Connor, named areas outside 06CB, Bink TV channels.
16. **HUD gauges.** The hostage success %, the gauges and the other data-only movies.
17. **Extras.** Gallery, artworks and videos are not described; soundtrack, magazines and shop are not checked.
    Chloe interludes, credits.
