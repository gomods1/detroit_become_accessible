# STATUS

## SESSION 32 (2026-12-06) - USE: anchors: close-up descriptions wait for the interaction

**Story position**: saves restored from saves/session26_start at the end (cp -rp, diff -rq identical). Three 02C runs
from chapter select, game launched directly, speech_log_only. dbh_access/settings.txt unchanged.

- **Finding (a) of session 31 explained and fixed**: interactive sequences start their clip when Connor comes near, not
  when he acts (0201C_sBedroomMagazine/Movie + mStart_WithCSI started while he followed Hank past the bedroom; its
  close-up description was spoken ~10 m away). Performing the prompt starts no new clip: the close-up is the cinematic
  camera taking over (layers 4, input 0) within ~70 ms of istart, either first.
- New description anchor **USE:<sequence>[/<clip>]** (features/scenes InteractionCamera, called by features/control
  when a hold starts up to 2 s after / 0.5 s before a prompt istart): fires for clips still playing (sequences now
  tracks Start/Stop per movie: Playing(); cleared when the loading bar initialises). When the started prompt named a
  point ("EXAMINAR (Kitchen Baseball Bat)"), only sequences whose name holds its words count (5-letter prefixes of
  words >= 4 letters, 2 needed), so an idle clip does not speak for another interaction ("scenes: ... playing, not
  for" in the log). Converted in all 25 files: 0201C_sBedroomMagazine, 0201C_sLivingBody, 0201C_sKitchenBaseballBat
  (the last two also fired early in old logs). New tools/seqfree.py lists SEQ: descriptions that fired while the
  player was free: the rest are establishing / proximity views (corridor, kitchen, porch) or analysis /
  reconstruction, right as SEQ:. scenes.py / coverage.py know USE:.
- **VERIFIED in game**: walking to the magazines no longer speaks at the clip start; EXAMINAR -> "scenes: interaction
  USE:0201C_sBedroomMagazine" at the close-up (camera 22 ms before istart). Bat: spoken at its close-up, twice (the
  second with the name guard). Living Body: not reached in these runs (no "Living Body" scanner item right after the
  report); same code path.
- Harness: load_checkpoint.sh sends wait400 before every key (the first key after bringing the game to front was lost:
  Enter on CAPITULOS did nothing, twice); route_02c_investigate.sh takes NORESTART=1. In one game instance keys kept
  getting lost even so; a relaunch (focus click) cured it.
- Findings, not fixed: (a) a search performed a prompt drawn at camera distance 6.9 m, the game cleared it 0.1 s later
  and the gesture missed (Connor stopped; a second Enter worked). (b) In the third run the magazines search walked
  back and forth ("Caminando hacia..." x3, "Has llegado") and the prompt never came. (c) Backspace in the bat
  analysis view says "La vista sigue abierta": correct, but it could say what is left (2 clues).
- sed -i rewrites CRLF files as LF (mod/scenes/hide.txt): edit those with Python bytes scripts only.

**Next (in order)**
1. Ask the user to try both settings (timed actions, investigation time) and the camera tutorial line.
2. Verify USE:0201C_sLivingBody in game; findings (a), (b) above; session 28's list (failed searches cheaper, arrows
   on a drawn prompt during a search, 02C to the end with capture + describe: new close-ups go to USE:).
3. Description debt (COVERAGE "seen, not described").

## SESSION 31 (2026-12-05) - camera tutorial key; search: neighbours and the place's scene; 02C kitchen door described

**Story position**: saves restored from saves/session26_start (cp -p, file times kept; checked with diff -rq). The
session-30 state is kept in saves/session30_end. Five 02C runs from chapter select, game launched directly,
speech_log_only. dbh_access/settings.txt unchanged (timed_actions=20, investigation_time=0).

- **Camera tutorial key VERIFIED**: GLOBAL_TUTORIAL_01 draws pad button 7 with KeyboardDisplay.getR1Binding =
  QDF_GetVariable(VARTYPE_INT, "iKeybinding_Switch_Cam") (lowercase b), not iKeyBinding_R1. prompts::PadButtonKeyName
  reads it for button 7: 02C now says "Tecla: Control." (was E); a lone Left Ctrl switched the camera with the mod
  running (shots/s31_cam_a/b.png). Ctrl is not hidden by difilter.
- **Search fixes VERIFIED (02C, Corridor Kitchen Door Blood)**:
  1. A prompt anchored on the player counts for the place only if it names the place: a shared word ("Blood") made the
     search perform "ANALIZAR (Living Carlos Blood)" on the way.
  2. While walking, a search (and a B walk's stop-on-the-way) ignores prompts that name another thing
     (FocusPromptLocked ownOnly): "ANALIZAR (Corridor Living Door Blood)" was performed at the kitchen door 0.5 s
     before the kitchen door's own ANALIZAR was drawn; run 5: drawn on the way, not performed. On arrival both count;
     one naming the place wins.
  3. The place's scene ends the search 2.5 s after it starts when no prompt of the place is drawn, and cancels the
     walk (before: at the end of the walk in progress, 12 s, and the walk went on after "búsqueda detenida").
- 02C kitchen door, measured: before other clues, walking there plays 0201C_sCorridorKitchDoorBlood (taste); once the
  body was analysed, only the look hint 0201C_sHokamiKitchenDoorBlood ("mantén Q para mirar") plays at the door and
  then again entering the kitchen; no ANALIZAR there in that state. The search ends on the hint ("Se ha activado la
  escena de este lugar"). Holding Q there looked at the body, not the door.
- **Described**: SEQ:0201C_sCorridorKitchDoorBlood/Movie (kitchen doorway), 25 languages (translator agent),
  validate_lang 24/24; heard in run 5. COVERAGE regenerated.
- CLAUDE.md: the build note held a literal backspace byte ("mod\build.bat" eaten): fixed; build from Git Bash with
  cmd //c 'mod\build.bat' (from PowerShell the deps check fails).
- Findings, not fixed: (a) run 5 spoke the Bedroom Magazines description (Connor leafing through magazines) while
  Connor stood at the kitchen door, ~10 m away: check which sequence fires it (dumps/logs/s31_02C_run5.log, 330.2 s).
  (b) A search started right after the route's last line can meet an Enter-announced prompt: Enter performed
  "EXAMINAR (Living Inscriptions)" just announced (correct behaviour; test scripts should wait before Enter).
  (c) The report's objective ("EL INFORME HA CONCLUIDO") arrives ~30 s after "INVESTIGA LA ESCENA" and ends a search
  in progress ("a new objective while searching").

**Next (in order)**
1. Ask the user to try both settings (timed actions, investigation time) and the camera tutorial line.
2. Finding (a) above; then session 28's list: failed searches cheaper, arrows on a drawn prompt during a search, 02C to
   the end (capture + describe), finding 3 repro (log digit keys).
3. Description debt (COVERAGE "seen, not described"): 01C shop intro, 02C 0201K_sDoorBathroomTP / 0201K_sIntro,
   04K, 05C, 05K, 05M, 06CB, 06MB items.

## SESSION 30 (2026-12-04) - "More investigation time" VERIFIED (movie hold); a scene ends a walk

**Story position**: saves NOT restored (the save-folder removal before the copy was blocked by a Claude Code safety
check): the INTER_3 folders hold 02C chapter-select progress from this session's runs. Restore them from
saves/session26_start (cp -rp, keep file times) before the next story test. dbh_access/settings.txt: timed_actions=20,
investigation_time=0.

- **Found the close-up hold** (re/NAV_RE.md 9d): the sequence-event handle is movie + 0xd0 (session 29 watched the
  static clip resource). Every playing movie is advanced by FUN_140826440(movie, dt seconds); +0x294 bit 4 = held
  (advance 0), +0x1e4 = movie time ms, +0x1f8 speed. MEASURED: entering the inscriptions close-up sets Hank's stage-D
  movie flags 0x1 -> 0x11 and freezes its time; no script message is involved.
- **"More investigation time" VERIFIED in game**: sequences::SetHold hooks FUN_140826440 and gives the clip of a listed
  timer stage (0201C_sHouseHankAgendaD) dt 0 while it plays freely (flags & 0x11 == 0x1) for the setting's minutes
  of game time, then lets it run; no game memory written. 02C with 2 min: D held 383 -> 503 s (time 0), then played,
  Hank left at D +278 s (D +158..171 s without). The session-29 message sender, its DispatchMessage hook and safe
  points are removed (dev command "msg" gone; "investtime N" stays).
- **Settings page VERIFIED**: second control "MÁS TIEMPO PARA INVESTIGAR" (Off / 5 / 10 / 20 minutes); on the page
  Left / Right move between controls, Up / Down change the value. 10 minutes -> applied, spoken ("10 MINUTOS"),
  saved, loaded after a restart. Strings in all 25 languages (translator agents; validate_lang 24/24 + ENG). README:
  settings table and assist entry.
- **Blind-route bug fixed and VERIFIED (02C)**: a walk to Hank running when the cordon scene starts went on after it
  toward Hank's old spot in the street, back out through the cordon, where no path leads in again (Connor stuck in the
  crowd, "Atascado"). features/control now cancels any walk while a sequence camera holds the player (camera layers
  > 0 and player input != 1) for 1 s ("Caminata cancelada"); after the scene B aims at where Hank is now. Run 3
  reached "INVESTIGA LA ESCENA DEL CRIMEN".
- New tools/playtest/route_02c_investigate.sh (checkpoint -> investigation with the player's keys; dev commands as
  arguments). dev seqwatch now logs the live movie once a second ("moviewatch") and seqdump includes it.
- Finding, not fixed: the 02C camera tutorial (THOUGHTS_0101M_TUTO_CAMSWITCH_PC, iPadButton 7) is drawn with
  **L Ctrl** on screen (shots/s30_yard.png) but the mod says "Tecla: E." (the R1 binding it reads).
- Crash check of the movie hook: crashloop.sh 10 "SOCIOS" "LLEGAN A LA ESCENA": **10/10 loaded**, 0 crashes
  (dumps/s30_crashloop.txt; the 8 gcwatch "pushes blocked" lines are in every log since session 24).

**Next (in order)**
1. Restore the saves (above). Ask the user to try both settings (timed actions, investigation time).
2. Camera tutorial key: find where GLOBAL_TUTORIAL_01 takes the PC key for CAMSWITCH (L Ctrl) and speak that.
3. Session 29 item 2: verify the scene-ends-search change on the 02C kitchen door; then session 28's list.

## SESSION 29 (2026-12-04) - 02C time limit measured; "more investigation time" NOT working yet; scene ends a search

**Story position**: unchanged (saves restored from saves/session26_start at the end). Six 02C runs from chapter select
("SOCIOS" / "LLEGAN A LA ESCENA"), game launched directly, speech_log_only. settings.txt back to timed_actions=20.

- **User decision (2026-12-04)**: the 02C time limit gets an opt-in "more investigation time" setting (not only faster
  searches, not a freeze while browsing lists).
- **Measured** (re/NAV_RE.md 9c): Hank's agenda A..D then 0201C_sHouseHankLeave; with no analysis Hank leaves ~265 s
  after "INVESTIGA LA ESCENA DEL CRIMEN" (D +158..171 s). The game itself holds stage D while Connor is in a close-up
  (D lasted 222 s with a ~60 s inscriptions close-up) and sends no HANK.* message for that.
- **Built, dormant**: assists can send script messages like the scripts' MESSAGE_SERVICE.DispatchMessage (service =
  the handler's `this`, captured; sends only at safe points: inside the script DispatchMessage hook and after sequence
  events; the clock tick hung the game, and FUN_1404368c0's object is a registry entry, not the service: hung too,
  dumps/s29_hang_invest*.dmp). The hold sends HANK.AGENDA.PAUSE when D starts and retries until heard: **nobody
  listens** during D (20 s of retries), so Hank still left at D +158 s. Not on the settings page; dev commands
  `investtime N`, `msg NAME`, `seqwatch PART` / `seqdump TAG` (D's clip / sequence / handle bytes never change: the
  clock is elsewhere).
- **Built, NOT verified in game**: a place search stops going round the place once a sequence named after the place
  played during the search (02C "Corridor Kitchen Door Blood" / 0201C_sHokamiKitchenDoorBlood walked 12 s more);
  says search_scene_played (25 languages). The scene alone does not end it (Living Body's prompt comes 0.5 s after
  its scene).

**Next (in order)**
1. More investigation time: find what holds a SEQUENCE_CONTROLLER_PLAY stage during a close-up (re/NAV_RE.md 9c
   leads) and hold D the same way from a safe point; then the setting (off / 5 / 10 / 20 min) on the page,
   strings in 25 languages, README. Ask the user to try the timed-actions page meanwhile (session 28 item 0).
2. Verify the scene-ends-search change on the 02C kitchen door; then session 28's list (failed searches cheaper,
   arrows on a drawn prompt during a search, 02C to the end, finding 3 repro).

## SESSION 28 (2026-12-02) - mod settings page in the game's Options ("DETROIT ACCESS")

**Story position**: unchanged (saves restored from saves/session26_start after every test). Game launched directly,
speech_log_only. dbh_access/settings.txt on the dev machine holds timed_actions=20 (x2) for the 02C report tests;
players start with Off.

- **Settings tab (rule 18) VERIFIED**: Options now lists "DETROIT ACCESS" after CONTROLES (main menu and pause menu:
  the pause menu builds its own options movie, the page is added there too). Enter opens a page made of the game's
  own MenuChoicesList_v2: "MÁS TIEMPO PARA ACCIONES CON LÍMITE, DESACTIVADO" + the help text drawn as the Difficulty
  page's description. Up / Down change the value (Desactivado / 1,5 / 2 / 3 veces), spoken by the existing value
  reader, applied at once (assists::SetTimeFactor), saved to dbh_access/settings.txt; restart -> loaded, the control
  opens on the saved value. Escape goes back. features/settings (its header explains the build).
- How: abc.cpp injections can now pass **members of `this`** (protected / private, by the trait's own QName) and be
  **chained** (several calls in one prologue). Four injections (PATCH_TARGETS "AS3 injections"):
  MENU_OPTIONS_PC.QDF_OnInitialize(+_menu) -> new MenuOptionsPage(14) + addPage; MenuMainOptions.setFromMainMenu
  (+_list, _menuButtons, _onButtonValidate) -> MenuButton_v2 with targetID 14; MenuOptionsPage.setInitVars
  (+_list, _container) -> controls; MenuChoicesList_v2._changeChoice(index)(+_data) -> value change (and lends a typed
  Vector.<MenuChoiceData>: a throwaway MenuCheckBox's vector, slice(0,0)). gfx::CreateObject = AS3 MovieRoot slot 47
  (root at MovieImpl+0x18, vtable 0x19fc9c0; +0x58 was wrong), gfx::SetMember. Page id 14: the button bar's table has
  0..13 (13 = video apply bar); 14 -> back-only bar.
- End to end: 06CB fight QTEs with the stored setting x2 (no dev flag): 1.0 s slow-motion QTEs -> 1.7-2.0 s, plain
  ones 2.0-2.6 s, mash 3.45 s, two-option 10.95 s (as session 27).
- Load-crash re-measure (AS3 change): crashloop_vanilla.sh 10 with the mod, CONTINUAR route: **10/10 alive**
  (dumps/s28_crashloop.txt). The script now takes DBH_LAUNCH=direct and does the focus click.
- **Stability of the settings page (all crash / hang loops, this build)**: CONTINUAR loop 10/10; chapter-select loop
  (crashloop.sh "SOCIOS" "LLEGAN A LA ESCENA") 15/15; new tools/playtest/crashloop_pauseopts.sh (CONTINUAR -> pause ->
  Options -> DETROIT ACCESS -> change the value and back -> MENÚ PRINCIPAL -> CONTINUAR: three options movies with the
  page destroyed around level loads): **1 hang in 21** with the page built at QDF_OnInitialize (run 1: UI frame
  stalled while the main menu's options movie was being built during the level -> menu transition; a game thread
  waiting in its cross-thread dispatch FUN_140302550, no mod code on any blocked stack; dumps/s28_hang_pauseopts1.dmp,
  tools/re/allstacks.py), 20/20 with the page disabled (dev flags skip_DBHA_opt*). Not proven causal, but the page is
  now built **only when the player opens Options** (MENU_OPTIONS_01.QDF_onShow + MenuMainOptions.show; setInitVars({})
  hands over the page's members): nothing at startup or during loads. Lazy build: **30/30** pause loops clean; the
  page verified from the main menu and the pause menu. (The 8 gcwatch "skipped root push" lines at ~10 s are in every
  log since session 24: not new.)
- screens: descriptions are read once two reads 150 ms apart agree (max 2.5 s): page titles type themselves out and
  "Detroit Acce" was read cut; now "Detroit Access. <help>".
- Strings settings_title, set_timed, set_timed_help, set_off, set_times_15/2/3 in 25 languages (translator agent;
  validate_lang 24/24). README.md created: install, settings, difficulty advice, honest assist list (rule 22).
- Harness: the first key sent right after keys.py brings the game to the front is often lost (main menu): start key
  sequences with `wait400`.
- Not done: the labels follow the mod's language at options init; a language change inside Options relabels them only
  at the next launch / pause. Per-setting help when there are several settings (one description text now).
- Session 26 finding 3 ("1" ignored at HABLAR after the walk was cancelled): the s26 log shows the walk was NOT resumed
  ("offer near 'dev point'; not resuming") and digit keys are not logged: needs a repro during the 02C replay.
- **02C replayed twice** (chapter select "SOCIOS" / "LLEGAN A LA ESCENA"; logs dumps/logs/s28_02C_run2.log):
  - VERIFIED built items of session 26: (1) Enter on a place inside the inscriptions close-up says "La vista sigue
    abierta: el juego espera una de sus acciones" and does not walk; (2) analysis markers and reconstruction events say
    "pulsa Intro" (no dev names).
  - NEW, VERIFIED: Backspace in a reconstruction before every event is analysed (the game draws "Salir" only then,
    QDF_showExit) says "La reconstrucción no se cierra hasta analizar todos los sucesos. Intro busca el siguiente."
    (string reconstruct_not_done; before: silent, the Tab did nothing). After the last event the exit works.
  - **Finding: 02C's investigation has a time limit.** Both runs ended about 10 minutes (log time, game mostly in
    front) after "INVESTIGA LA ESCENA DEL CRIMEN": sequence 0201C_sHouseHankLeave ("Bueno, yo me largo"; Connor:
    "Solo necesito cinco minutos"), Hank leaves, chapter ends (43 % with 2/10 clues, 51 % with 4/10), the next
    chapter (02K) starts. Leads: TopStartOpenSpaceTimer in extract/lua/000d6_26 ("00 - Intro"), 0201C_sTimerHankLeave.
    The timed-actions setting does not cover it. What costs the time on the blind route: searches that find nothing
    (Kitchen Missing Knife, Corridor Kitchen Door Blood: 30-50 s each, "No aparece ninguna acción aquí"), a search for
    one item that ignores another drawn prompt (arrows are not taken while a search walks: "down" for the knife did
    nothing until B cancelled the search), and harness overhead. Ask the user: an opt-in "more time for
    investigations" (measure the timer first) and/or faster searches.
  - 0201C_sCorridorKitchDoorBlood (Connor tastes the blood at the kitchen door) seen without capture frames (capture
    not restarted for run 2): capture it next 02C run, then describe.

**Next (in order)**
0. Ask the user to listen to one slowed QTE / timed choice (x2 is set on this machine) and to try the settings page.
1. 02C investigation timer (finding above): measure it from the Lua, ask the user about an assist; make failed
   searches cheaper; let arrows act on a drawn prompt during a search. Then 02C to the end (report with chosen answers, now with x2 time; blue-blood scan, ladder, attic,
   deviant; capture + describe); finding 3 repro (log digit keys); ask the user about the attic items in Places.
2. Session 24 list: 03M replay + describe, 01C other endings, 01KA shop intro, 05K areas, 06CB warehouse, 07K.
3. More settings on the page (speech verbosity, cues) as features need them (ROADMAP M9).

## SESSION 27 (2026-12-02) - timed-actions assist: engine clock slowed while a timed choice / QTE is drawn

**Story position**: unchanged (saves restored from saves/session26_start after every test; tools/playtest/
qte_fight_06cb.sh restores them itself). Logs dumps/logs/s27_*.log.

- **Timed actions (user request: more time for QTEs and timed choices, opt-in)**. Two ways compared in game
  (re/NAV_RE.md 9b): (1) dividing the engine time scale (+0xe4 of the clock object at exe global 0x142a171e0, what
  the game's own slow motion uses) doubled the 02C car choice (5.7 -> 11.7 s) and plain fight QTEs, but NOT the QTEs
  inside the fight's own slow motion (06CB warehouse: they ignore the time scale; 1.0 s at any scale), even with the
  sequences' time-scale controller hooked; (2) slowing the engine clock tick itself (FUN_1405c6010: raw clock,
  scaled clock, frame time) slows everything. **Chosen: (2)**, VERIFIED at x2: car choice 11.7 s; fight QTEs
  1.31/1.51 -> 2.51/2.72 s; slow-motion QTEs 1.0/1.0/1.3/1.2 -> 1.94/2.01/2.51/2.41 s; mash 1.78 -> 3.49 s;
  two-option QTE 5.25 -> 10.96 s. On from the first frame the prompt / choice is drawn (2 ms after the countdown
  starts), off when it is answered or gone. features/assists; choices::TimedShown, prompts::TimedVisible.
  Off by default; dev flags qte_time_2 / qte_time_3 until the settings tab exists. NOT checked: how voices and sound
  sound while slowed (the user should listen once), and whether QTE successes still register (all were unanswered).
- Dropped: the difficulty-factor loader hook of session 26 (no effect on any timer).
- 02K route_02k_fight.sh is broken: Enter at Alice's door says "a door passed on the way to Alice; not searching"
  and the walk continues; walking to "DNCorridor Door Todd" arrives with no prompt drawn. Not investigated.

**Next (in order)**
0. Mod settings tab in the game's Options (rule 18, ROADMAP M9): first setting "more time for timed actions"
   (off / x1.5 / x2 / x3), persisted; then README entry (rule 22). Ask the user to listen to one slowed QTE.
   Plan (read from extract/as3/MENU_OPTIONS_PC, not built): MENU_OPTIONS_01._initPages builds pages with
   new MenuOptionsPage*(id, backId) and _menu.addPage(page); MenuMainOptions.createButton(locKey, pageId) (private)
   adds a MenuButton_v2 to _list (protected) with VALIDATE -> _onButtonValidate (protected) -> CHANGE_PAGE(targetID).
   Controls: MenuCheckBox(label, onText, offText, engineEvent, varName) / MenuChoicesList_v2(label,
   Vector.<MenuChoiceData>, engineEvent, varName); page.addComponentWithEvent(c); a change dispatches
   SEND_ENGINE_EVENT -> ExternalInterface.call(engineEvent, {varName: value}) (the mod sees these); select(i) /
   selectData(v) set the shown value. Native side: AS3 MovieRoot vtable exe+19fc978 (found by the string
   "Exception in CreateObject"): [56] CreateObject(Value*, className, args, nargs) FUN_14103cfe0, [57]/[58] likely
   CreateArray / CreateFunction; get the root from MovieImpl (check +0x238 at runtime). Needed: an abc.cpp operation
   that makes chosen private/protected traits public (_menu, _main, _list, _menuButtons, _onButtonValidate), then in
   the options movie's own context (movie affinity) create the page and its controls, add the page and a main-list
   button. Labels: mod strings (non-'$' text; check QDText shows raw text). Store the value in dbh_access.
1. Session 26 list (02C built items, 02C to the end, open findings).

## SESSION 26 (2026-12-02) - 02C shower lock solved; stale-object crash; search / naming fixes; 02C report reached

**Story position**: unchanged (saves restored from saves/session26_start at the end; newest chapter file 0701K;
CONTINUAR resumes the checkpoint file, 06CB warehouse). Four 02C runs from chapter select ("SOCIOS" / "LLEGAN A LA
ESCENA"), game launched directly, speech_log_only. Logs dumps/logs/s26_02C_run1-4.log (run2 = the crash).

- **Shower lock (finding 1) solved**: the look-around view's clue (the statue) is drawn only with the camera tilted
  ~1000 mouse counts down; the old scan rows reached 320. The scan now sweeps serpentine rows (eye level, +400, +800,
  +1200, -400, -800; 240-count steps) and stops when a prompt is SHOWN (unlabelled prompts are read 2.5 s later; the
  scan used to turn past them). VERIFIED twice: found in 17 s (row 800), "Shower Statue, flecha abajo", Enter ->
  "¿OFRENDA RELIGIOSA?", control back. The look icon's angle is always 330 (not a direction; the backyard door clue
  was down-left, the statue down): spoken now "pulsa Intro para mirar alrededor" + "Buscando en la vista." / "No se
  ha encontrado nada en esta vista." (in_look_around, look_scan, look_scan_none; 25 languages). The camera tutorial
  (THOUGHTS_01C_TUTO_CAMERAMP_PC, also in 01MB's painting view) now says Enter looks around (25 languages).
- **Crash** (DINPUT8 +0xe0d5c, gesture::Spec::~Spec, after leaving a reconstruction with Tab): reconstruct.cpp.obj was
  stale (Spec gained a member in gesture.h). ninja had **no header dependencies** for ~10 objects (cl's Spanish
  /showIncludes prefix garbled by some consoles). Clean rebuild; mod/build.bat now rebuilds from scratch if any
  object lacks deps (build with `cmd //c mod\build.bat`). The same exit afterwards, twice: no crash. Earlier
  unexplained crashes may have had this cause. Addresses resolved with dbghelp + the deployed pdb (SYMOPT 0x40).
- VERIFIED: unnamed actions named by 3D distance ("EXAMINAR (Living Body)" / "(Living Inscriptions)"); unlabelled
  prompts name their engine action ("Shower Statue, flecha abajo"); 02C objective hints (victim -> "Para el objetivo:
  Living Body"; result thoughts like INDICIOS DE LUCHA are not goals); a search does not perform a prompt while
  another drawn prompt takes the same input (body vs knife, both "down": it waited 0.4 s until the knife's hid, then
  the body analysis opened; before, the drag failed the body and opened the knife); a raised target (Talk To Hank
  Recon, y 1.38) is retried at floor height (reached the living room, stopped 2 m short).
- **Report to Hank (session 25 finding 2) reached**: "1: HABLAR" appears when Connor stands in a zone ~1.6 m from
  Talk To Hank Recon (from the hall side, e.g. (1.90, -1.75)); walks to "Hank" stop at 2.5 m, outside it. Hint REPORT
  -> "talk to hank recon". The report is a chain of **5-second timed choices** (where it began, how the victim
  attacked, what the android did...): the spoken list ("1: ... 2: ... 3: ... Con tiempo límite; por defecto ...")
  takes about as long as the timer. The defaults gave a wrong account -> MISIÓN FALLIDA (63 %).
- 9 new 02C descriptions (statue close-up, missing knife, report intro and dialogue shots, fail) by a describer agent
  from shots/capture/02C (seqmap_s26run1/3.tsv), 25 languages; validator 24/24. tools/seqmap.py --since HHMMSS: a
  chapter played several times a day mixed the runs' clock offsets (frames came from other days).
- Built, NOT verified: a search started inside a close-up that has no exit yet says leave_stuck instead of walking
  (the bat search walked 5 times from inside the inscriptions close-up, "Detenido a 11 metros"); no unlabelled names
  on analysis markers / reconstruction events ("Clues Carlos 02, pulsa Intro", "Living Body, pulsa Intro" were said).

- **User request (later in session 26): more time for all QTEs and timed choices, opt-in, through the game if it
  can, else through the mod.** Findings (re/NAV_RE.md section 9): the game's own difficulty factors for "PAR" QTEs and
  dialog choices are 1.0 at every difficulty (its maximum; Casual gives no extra time); writing 3.0 or 0.5 into them
  (also through a hook on the game's own settings loader, before the actions start) left the 02C car choice at
  5.2 s: they do not drive that countdown. So the game cannot do it: it must be the mod. Built, inert by default:
  features/assists (timed-actions factor, loader hook + re-apply; dev flags qte_time_2 / qte_time_3 / qte_time_half,
  dev command "qtetime X"), dev commands "cfg" / "cfgset OFF VAL", dev stack capture of the countdown callers.
  Choice countdown RE in progress (FUN_140b604e0, timer object +0x204). Still needed: (1) find what advances the choice
  and QTE timers (or the engine time scale) and slow it while a timed choice / QTE is drawn; (2) the setting itself
  in a mod settings tab of the game's options (rule 18; ROADMAP M9), off by default; (3) README entry (rule 22).

**Open findings (02C)**
1. Timed report choices (5 s) are too short to hear the options: the game's Casual difficulty timer factor
   (SetDifficulty*TimerFactor) or an opt-in assist (rule 22); user to decide.
2. Talk zone: a walk to Talk To Hank Recon from the east stopped 2 m short (outside the zone); from the hall it works.
3. "1" was ignored at HABLAR when the mod had cancelled the walk 1.6 m into the zone (choices stop the walk); after a
   walk that arrived, 1 worked. Not understood.
4. ANALIZAR in the inscriptions / knife close-ups is named "(Clues Carlos 02)" (nearest analysis point); People lists
   "Hank Doppel"; O spoke "Para el objetivo" twice; attic items (floor 1: trap door, attic chair, curtain) are in
   Places from the start: a spoiler? User to decide (with the ladder trace).
5. Knife rack clue (THOUGHTS_0201C_EXAMINERACK02): no prompt found at Kitchen Missing Knife (the search gave up).

**Next (in order)**
0. Timed-actions assist (user request): finish the timer RE (re/NAV_RE.md 9), implement, measure on the 02C car
   choice (5.2 s) and a QTE; then the mod settings tab (rule 18) so the player can turn it on.
1. Verify the two built items (02C: Enter for a place while a close-up waits; analysis markers without names).
2. 02C to the end: report with chosen answers (play the timed choices quickly), blue-blood scan, ladder, attic,
   deviant; capture + describe. Ask the user about open findings 1 (timed choices) and 4 (attic in Places).
3. Session 24 list: 03M replay + describe, 01C other endings, 01KA shop intro, 05K areas, 06CB warehouse, 07K.

## SESSION 25 (2026-12-02) - focus click fixes "swallowed keys"; 02C cordon, look-around views, close-ups

**Story position**: unchanged. CONTINUAR resumes from the checkpoint file, which holds **06CB's warehouse**
(endMissionFailedBeforeWarehouse), not 07K as session 24 wrote; the newest chapter file is still 0701K. Saves
restored at the end from saves/session25_start (taken at the start). Game launched directly, speech_log_only.

- **Swallowed keys solved (user's diagnosis)**: injected arrows / Home / Enter vanished system-wide (letters, F-keys,
  Shift passed) because the game window never got real focus at launch; SetForegroundWindow says "front" but is not
  enough. restart.ps1 now does `keys.py focusclick` (one click near the top-right corner during the logos). VERIFIED:
  menus, chapter select and play took injected keys all session. Never click while a menu button is focused: the
  click pressed CONTINUAR. (Sessions 23-24's "another program's hook" was this.)
- Harness: `keys.py away` / `k.sh P=1` put another window in front (injected Alt+Tab) after each command so the game
  clock stops between commands (02C's investigation is timed: Hank left, "crime unsolved", while I was coding).
  SetForegroundWindow on the terminal was refused, then hung, so Alt+Tab only.
- VERIFIED 02C fixes:
  - Following Hank from the car: Hank is behind the police tape (no path to him or to any ring point). People now
    get the level's script-zone spots within 10 m as fallback destinations ("near" points; arriving says "stopped N
    m away"): the walk reached a cordon zone and the cordon scene played (17 s; before, 40 s of steering into the
    crowd). A no-path walk that never moved now steps 1.2 m toward the target before retrying.
  - Backspace in a close-up that has no exit yet (knife: waits for its two actions) says 2.5 s later "La vista sigue
    abierta: el juego espera una de sus acciones" (string leave_stuck).
  - Labelled hold-Q actions (ANALIZAR in close-ups) say "mantén Q", not "mantén Q para mirar".
  - **Look-around views** (fixed "analyse" camera after opening a door / curtain, hint "pulsa Intro para mirar hacia
    arriba a la izquierda", no anchor on screen): Enter now scans the camera (left/right at five heights) and stops
    when another prompt is drawn. Backyard door: found ANALIZAR after 35 s, Enter analysed it ("HUELLA DE ZAPATO",
    "EL SOSPECHOSO NO ESCAPÓ POR AQUÍ"). The bat search took the bat's own prompt. The Enter-only body analysis and
    reconstructions worked again.
  - Holding Q on a "mantén Q para mirar" hint in the living room analysed blood on the floor (clue 6/10): look hints
    are part of the investigation.
- Built, logged, not checked: prompts matched to their engine action by the game's fDistance, which is the
  **camera's** distance (body prompts 7.6 / 7.9 m with the player 1.5 / 2.5 m away): searches took the wrong
  same-label prompt ("EXAMINAR (Kitchen Fallen Chair)" opened the magazine, "(Living Knife)" was the inscriptions).
  Read the `actionfor:` lines in the log next run. Unnamed actions still take the nearest locator's name (both body
  prompts are called "Living Inscriptions": NameAt).
- 6 new 02C descriptions (backyard door, two kitchen window looks, living-room default shot, closet, bedroom
  magazines) in ENG + SPA by a describer agent; other languages by a translator agent (validate_lang). Logs:
  dumps/logs/s25_02C_run1-9.log; captures in shots/capture/02C.
- 02C chain from the objective texts (THOUGHTS_0201C_*): report to Hank -> find the deviant -> blue-blood scan (R2 /
  RMB, TUTOBBLOOD) -> "did not escape this way" -> ladder -> clues lead to the attic -> deviant found.

**Open findings (02C)**
1. **Shower blocks the player**: after ABRIR the curtain the view locks on the rA9 wall with "look up-left"; no
   prompt shows at any camera angle (scan and manual sweeps); Tab / Backspace / WASD do nothing; Connor stays there
   (also session 24). Level script 0001c_94 (zBathCurtain) listens for RAxis_Ver/Hor (right stick) and has Statue /
   STATUE_EXAMINED ("¿OFRENDA RELIGIOSA?"). Next: the engine's right-stick axis vs the mouse, the statue
   ("carlosstatue" object) prompt, the game's gamepad mapping.
2. "Report to Hank": no talk prompt at "Talk To Hank Recon" nor next to Hank after 5-6/10 clues.
3. Walking toward the ladder trace froze Connor near the bathroom door (turns, never moves): likely zBathCurtain's zone.
   Places lists "House Corridor Ladder Trace" from the street (a hint of the attic: user to decide).
4. The look scan is slow (35 s): try the hint's direction first and a coarser step.
5. Car exit: B before SALIR says "Detenido a 2 metros" (no walk while seated).
6. "Caminata cancelada" is spoken when a search's walk stops because its prompt appeared.

**Next (session 25 onward, in order)**
1. 02C shower lock (finding 1), then report to Hank and the attic; capture + describe the attic and the deviant.
2. Check the fDistance matching (actionfor lines) and NameAt for unnamed actions.
3. Session 24 list: 03M replay + describe, 01C other endings, 01KA shop intro, 05K areas, 06CB warehouse, 07K.

## SESSION 24 (2026-12-01) - 01MB replayed + described (25 languages); 02C replayed (captured); many walk / helper fixes

**Story position**: unchanged in intent (07K next), but chapter-select replays of 01MB and 02C overwrote the saves:
restored at the end of the session from saves/session24_start (newest chapter file: 0701K, so CONTINUAR -> 07K).
Game launched directly, speech_log_only. CLAUDE.md had been deleted by accident in 9c5def9: restored (2aafd70).

- **01MB The Painter** replayed twice with capture.py (new branches: identity / despair painting, table painting,
  empathy; 63 % then 72 %). Described: 54 lines (ENG + SPA by a describer agent from shots/capture/01MB, 23 other
  languages by translator agents; validator 24/24). VERIFIED in game: @01MB, bus arrival and hall lines spoken.
- **02C Partners** replayed (bar -> Hank -> crime scene, 4 runs; captures in shots/capture/02C, seqmap_run1-4.tsv,
  logs dumps/logs/s24_02C_run1-4.log). Described: 34 lines (bar, arrival, cordon, house, body / bat
  reconstructions, shower), 25 languages (validator 24/24); COVERAGE 02C 75/126 seen, 0 undescribed. Not heard in
  game yet. The attic / ending were not reached: 02C still needs a replay past the clues (capture + describe).
- Crash loop after the session's changes (choices.cpp touches gfx values): crashloop.sh 10 "EL PINTOR": 10 loaded, 0
  crashed.
- VERIFIED fixes (01MB / 02C):
  - Door detour: a door with no prompt (Carl's house doors slide open by themselves) resumes the walk once; a
    fruitless full door search goes on to the destination instead of looking around.
  - Stairs: approach points after a stairs chain that ends on the upper flight (Carl's bed from the hall).
  - Objective hints 01MB (package -> entrance table, curtains, dining table, studio, clean); helper skips
    direction words ("FELLDOWN" picked "Connor Slow Down").
  - Task-hook "...VALIDATED" result slots not spoken at creation (were said before they happened).
  - Objective banner right after the task hook said it: not repeated.
  - O: reads the list in full even right after the HUD said it, and points at the last goal again (also goals
    chosen by name). A later objective naming nothing clears an old goal (unless within 5 s: a sub-step).
  - A new objective ends a running place search (trigger zones: dining table).
  - Same choice rebuilt by the game (speed chess): said once ("same offer again").
  - Reconstruction: when the ring turns find nothing, a raw camera scan (left / right at 3 heights) finds the event:
    02C "VINIERON DE LA COCINA" (only visible turned left and down) found after 6 steps. Earlier "can't leave the
    reconstruction" was the game window losing focus (user), not the mod: Backspace leaves ("view closed").
  - Place search: prompts drawn while walking count only on the spot (0.6 m): the body search no longer performs the
    knife; the body's own (mis-named) prompt is taken.
  - 02C spoilers / noise hidden: "Attic Android" (the hidden deviant, was in People), CSI / Connor / Hank script
    zones, pace zone. Police cordon zones kept (the way in).
- Built, NOT verified yet: Backspace leaves any close-up (exit prompt, else the game's Tab); prompts naming another
  thing count only on the spot (bat search took the chair); Actions view keeps two same-named actions at different
  spots (body + inscriptions EXAMINAR); unnamed Actions focus uses its label; deferred objectives no longer end a
  fresh search; validated choice option dropped from the next offer (painting listed the chosen theme); helper
  ignores thoughts inside reconstruction / analysis views (pointed at "knife" and walked out of the view); one 2 s
  path retry when a walk fails without moving (did NOT help the 02C car exit); prop words (People listed Pillow,
  Stair Lift, Curtains in 01MB); in_look now "press Enter to look ..." (25 languages).
- Refuted: real characters vs props by the locomotion component (null for everyone until they walk).

- Later in session 24: 02C played to its time-out ending ("CRIMEN SIN RESOLVER": Hank leaves; 02C 77/126 seen, 36
  descriptions, 0 undescribed, 25 languages). VERIFIED: the new 02C lines are spoken; the Actions view lists both
  EXAMINAR prompts by the body; the bat search takes the bat's own prompt (after the room-word fix: built, the
  chair case re-tested only before it); Backspace closed nothing when no view was open -> now silent in free play
  (built, not verified).
- At the end the main menu ignored Left / Right (Up / Down and the mouse worked; buttons hidden, Chloe close-up)
  after two relaunches; injected keys reach other windows. Not understood; check the menu by hand first next time.

**Open findings**
1. 02C car exit: the first B to Hank finds no path from Connor's spot by the car (also after 2 s); a second B, after
   the steer moved him a little, walks in. Needs a step off the spot before re-pathing (Nudge), not a time retry.
2. The reconstruction rings cost ~15 s before the camera scan; the camera scan could go first in reconstructions.
3. "Salir" (exit label) spoken as an event in reconstructions; walk names include prompt text ("Caminando hacia
   COGER (Bedroom Injection), flecha izquierda"; "Para mirar: Activities Chess").
4. 01MB stair lift: walks fail while Carl rides the lift (game blocks the stairs); a later B works.
5. "Clues Carlos 01-4" analysis points stay in Places after the body view closes (noise?).
6. The game's camera-angle tutorial (THOUGHTS_0101M_TUTO_CAMSWITCH_PC) is read with the game key E: fine by the
   rule (game keyboard key), but useless to a blind player; a tuto_ text could say so.

**Next (session 24 onward, in order)**
1. Verify the built items above (02C crime scene: Backspace on a clue close-up, bat search, Actions list).
2. 02C: replay to the end (attic, deviant) with capture.py and describe; hear the new 02C lines in game.
3. 03M replay + describe (description debt), then 01C other endings, 01KA shop intro, 05K areas, 06CB warehouse.
4. 07K by CONTINUAR (capture + describe as played).
5. Session 23 list items 3-4 (open findings, ROADMAP M9).

## SESSION 23 (2026-12-01) - playbook START_HERE.md adopted; F1 help per mode; dev helpers out of release

**Story position**: unchanged (07K next by CONTINUAR). Saves at the start: saves/session23_start (cp -rp).
**No game test this session**: Claude Code ran as a service in session 0 (over sshd); the game it launched had no
desktop ("game not in front"). A one-shot scheduled task to run the harness in the desktop session was refused by
the permission check: needs the user's permission, or Claude Code started from the desktop (CLAUDE.md pitfall).

- Playbook: template_generic.md became starting_points/START_HERE.md (rules 0-25; new: 22 assists opt-in and
  disclosed, 23 ask the engine, 24 build on the game's own accessibility, 25 offline first; SCREENS.md with play
  modes, CUES.md, gamepad 12.4, cues 13.7, speech scheduler 13.8). Copied into the repo; CLAUDE.md names it.
- New docs: SCREENS.md (46 screens: 11 verified; 31 play modes: 15 verified; gaps list), PLAYTEST.md (blindfold
  chain + edge-case matrix), CUES.md (mapping + the 3 cues in use). ROADMAP M9 lists the playbook additions.
- CLAUDE.md: the game's own accessibility (subtitles + size, difficulty, key bindings; no narration / TTS / AD) and
  online parts (survey statistics only).
- Built, NOT verified in game: F1 help (features/help.cpp): a list for the current mode (route preview >
  reconstruction > analysis > choices > menus > exploring); Up/Down/Home/End read, F1/Escape/Enter close; while open
  difilter::SetModal hides arrows, Home, End, Enter, Escape from the game (menus too). 14 strings in 25 languages
  (translator agents, validator 24/24 + new '|' entry-count check). help_keys removed.
- VERIFIED in game (main menu, SPA, build 20261201-102948, after Claude Code was restarted on the desktop): F1 opens
  "Ayuda, menÃºs del juego. Las flechas arriba y abajo leen esta ayuda, Escape la cierra." (context menu, 3 entries,
  modal claim on), F1 again "Ayuda cerrada." (claim off). NOT tested: arrows / Home / End / Enter / Escape inside the
  help: **injected arrow and Enter keys are swallowed system-wide** (SendInput, scancode or VK; F1 / F2 pass),
  also with the game closed: another program's keyboard hook. Suspect: launchtype.exe (started 09:24; the last
  key-driven tests ran ~08:30). Closing it was refused by the permission check: ask the user.
- Built (both configurations compile): CMake option DBHA_DEV (default ON); -DDBHA_DEV=OFF compiles out dev_cmd.txt,
  dev_flags.txt and Ctrl+Shift+F12 (release build dir mod/build-release, ignored).

**Later in session 23 (Claude Code restarted on the desktop; game launched directly; SPA)**
- VERIFIED: F1 help in the main menu, exploring, a choice, the analysis view and the reconstruction (right context,
  entries read, the game's menu focus did not move). Escape closing the help opened the quit popup: the modal claim
  now lasts until the closing key is released (verified: Escape / Enter close it with no effect in the game).
- VERIFIED: reconstruction events drawn only with the view on them (01C "the father was holding something") are
  found by turning the view (two rings around the character); the reconstruction was completed with Enter only.
- VERIFIED: the 01C chapter-end disclaimer (Flowchart01CPopup, overrides QDPopup.show) is now read in full.
- VERIFIED: crash loop after the AS3 change: crashloop.sh 10 "REH" (chapter-select loads): 10 loaded, 0 crashed.
- 01C replayed with capture.py and described: 26 SEQ lines in 25 languages (describer + 4 translator agents,
  validator 24/24), 14 clips reviewed as no line. COVERAGE 01C: 36/229 sequences seen, 27 descriptions. 01C's
  scripts have no chapter letter (0101_s...): capture.py / coverage.py patterns fixed, re/story_sequences.txt got
  the 182 DETROIT_0101_HOSTAGE_* names (tools: scratchpad extraction from BigFile class 0x10c0). tools/seqmap.py
  maps logged clips to capture frames through shared subtitles (for describers).
- Found and fixed, built NOT verified: the door detour took "Lift Door" for a terrace target, its search walked
  Connor into the lift and the "did not move" nudge dropped him out of the world (y -30962): lifts are no longer
  door candidates; a nudge lets go when the character drops 0.6 m. difilter::Injecting() now holds while a gesture
  holds a reserved key (a 2 s Tab hold was read as the mod's Tab). tuto_..._RECONSTRUCTREWIND (25 languages) replaces
  the raw "REBOBINA ... A" + "Tecla: A.".
- Found, open: (a) autowalk skirted 01C's radio trigger strip (ZSwatCaptainAtP1radio, hall): Allen's talk never
  enabled until Connor walked through it (a sighted player walking the hall triggers it); autowalk can bypass
  story trigger zones in general. (b) O re-read the objective but did not point at its place again ("Para el
  objetivo" only the first time). (c) Injected arrows / Enter were swallowed system-wide for a while (also with
  the game closed; F-keys passed), then worked again: another program's keyboard hook; cause unknown.
- Saves: restored to saves/session23_start (CONTINUAR -> 07K); after the 01C replays: saves/session23_after_01C.
  Logs: dumps/logs/s23_01C_run2.log (described run), s23_01C_run3.log.

**Next (session 23 onward, in order)**
1. Verify the built items: lift exclusion / nudge guard (01C: Enter on a terrace item before the door opens),
   Injecting fix (leave a reconstruction with Backspace).
2. Description debt: 01MB, 02C, 03M replays with capture.py (describe the same session); 01C other endings
   (0101_sOutHelicoEnd seen without frames); 01KA shop intro (0101K_sShopIntro); then session 22's list (05K areas,
   06CB warehouse).
3. Open findings (a)-(b) above.
4. ROADMAP M9 in order of player impact: mod settings in the game's options (rule 18), gamepad (12.4), speech
   scheduler (13.8), audio glossary. Tutorials still without a mod text for later chapters: 07M climb / jump /
   strafe / pod, 08M deconstruct / routes (list: SPA loc THOUGHTS_*TUTO* minus tuto_ keys).

## SESSION 22 (2026-12-01) - 06CB described (59 + 8 areas, 25 languages); named areas; silent objectives

**Story position**: unchanged (06CB replayed from chapter select at "ABANDONA LA ESCENA DEL CRIMEN", GUARDAR, several
times; runs end in MISION FALLIDA or at the staff door). Game launched directly, speech_log_only.

- **New, VERIFIED**: 06CB scene descriptions: 59 lines (@06CB, @06CB:leaveCrimeScene, 57 SEQ clips: arrival, crime
  scene, reconstruction, repair, Traci, hall, witnesses, memory videos, ghost) authored by an agent from
  shots/capture/06CB (4690 frames; observed only, no puzzle answers) and translated by 4 translator agents (validator
  24/24). Heard in Spanish through the chain. Not captured yet: interrogation end, staff door, warehouse, endings.
- **New, VERIFIED (entry)**: features/areas: authored named areas per chapter (scenes/areas.txt boxes; names + looks
  AREA:<ch>:<id> in scenes/<LANG>.txt, first sentence = name). Walking in (player free 1 s): the description the
  first time per load, then the name. Scanner lines name the area of a thing in another area (built, check).
  06CB: outside, entrance, hall, crime scene, red room (z+ side room, zPinkHub), violet room (z- side room,
  zPurpleHub), blue room (back of the club, zBlueHub), private rooms (pink-curtain corridor). Colours from screenshots
  shots/room_zplus, zplus_*, zminus_*, back_*.
- **Fixed, VERIFIED**: a chapter-select checkpoint load described the save's last state (06CB "ABANDONA" ->
  endMissionFailedBeforeWarehouse): the level's flowchart states cleared the chosen checkpoint; now kept until the
  main menu takes the focus again. Resume now "@06CB:leaveCrimeScene".
- **Fixed, VERIFIED**: objectives written without the pending flag (06CB EYE after Hank's talk: states 0-4, no flag)
  were never spoken: 2 minutes of silence until the game's own tutorial. objectives.cpp captures them too (about 10
  writes per chapter, none at load; texts the HUD said are skipped). "BUSCA EN LOS RECUERDOS DE LOS ANDROIDES" now
  right after HABLAR, helper points at the witness.
- **Fixed, VERIFIED**: the scanner grouped the game's interaction points by name ("EWitness (4)": only the nearest
  could be chosen); interaction points are now listed one by one ("EWitness 02 ... 6 de 12").
- hide.txt: 06CB crowd paths, colour hubs, zone sections, compass cells, tutorial triggers (Places 12, was ~25).
- Memory video two-step Enter VERIFIED twice (session 21 item 1). "LOCALIZA AL SOSPECHOSO. Salir": the "Salir" is
  still read on the tracking timeline's first frame.
- Test tooling: bot.py "arm" / "devnext" (dev channel pick of the next witness, retried until it exists; keys after
  it wait for success); dev "select" marks the item chosen like Tab. Enter right after a pick still goes to a newer
  prompt (ghost ESCANEAR): by design (newest wins).

- **VERIFIED (chain run 4, route_06cb_chain.sh, all 6 memories to "HUYÓ POR LA PUERTA DEL PERSONAL")**: scanner area
  tags match the game's words: after "VOLVIÓ A LA SALA ROJA" -> "EWitness 10, 14 metros, delante a la izquierda,
  Sala roja"; after "VOLVIÓ A LA SALA AZUL" -> "EWitness 18, 10 metros, delante, Sala azul". Entries: Sala roja / Sala
  azul / Reservados described on first entry. Flapped 6 times in 20 s on the red/blue border while a walk struggled:
  hysteresis added (current area holds until 1.5 m out of it) - built, not verified.
- After the chain (player keys): O -> helper "EGo Warehouse" -> ENTRAR (staff door) -> walk -> "REGISTRA EL ALMACÉN"
  -> helper "EStart Blue Blood" -> ANALIZAR (flecha abajo) -> "GOTAS DE SANGRE AZUL. MODELO WR400" -> "BUSCA UN RASTRO
  DE SANGRE AZUL". Game left in the warehouse (capture.py running: shots/capture/06CB).
- Found and fixed (built, not verified): People listed the deviants "Traci Blue Hair" / "Traci Accomplice" by name
  (invisible, 1 m from Connor at the staff door; in the warehouse among the stored androids) and Places the fight
  trigger "EStart Fight" on them: hide.txt TraciBlueHair, TraciAccomplice, zEStartFight. The ghost is a separate
  entity (TraciBlueHairGhost, filtered as noise "ghost").
- New areas (built, not verified): staff corridor (white-painted brick), warehouse (washing machines, trolleys of
  towels, pallets, lines of androids); "private rooms" box no longer covers the staff corridor.

**Description debt (user, 2026-12-01: "Why aren't you adding descriptions as you go?")** - COVERAGE.md:
- Played with no captures, 0-1 descriptions (replay with capture.py, then describe): 01C The Hostage (1), 01MB The
  Painter (0), 02C Partners (0), 03M From the Dead (0); also 01KA / 01MA openings (intro only).
- Captured but seen and not described was 06MB 61, 06CB 40, 05C 26, 05K 24, 04K 3: DONE from the captures in
  session 22 (42 new lines: 05C 3, 05K 10, 06MB 13, 06CB 16 incl. staff door + warehouse) and the rest reviewed as
  needing no line (tools/coverage_reviewed.txt: NPC actions under the play camera, door prompts, loops, clips sharing
  a described shot). Left: 06CB 11 (no frames: a few witness connections, Hank's house 06CA clips), 06MB 2 (fence
  climb, never on screen), 04K 3 (sMIntro, never captured), 05C 1, 05K 1. These need replays.
- Rule from now on (CLAUDE.md "Describe as you go"): capture every play session, describe before the session ends.

**Next (session 22 onward, in order)**
0. Skip-list audit (user, 2026-12-01: the debt fell mostly through tools/coverage_reviewed.txt, 66 entries the
   describer agents judged "nothing to see"): an independent agent re-checks every entry against the frames; my
   spot-checks: 06MB GuardsAlerted = same shot as the described drone arrival (ok); 05C HankShelterJacket = Hank
   passes in front of the camera, borderline; 05K sDoor* = door opens under the play camera (ok), but what a sighted
   player gets from them is the room behind: give 05K named areas from its room zones (Hall, Storage, Zlatko's room).
   Description debt above: catch-up replays of 01C, 01MB, 02C, 03M with capture.py (describe the same session), then
   the replays for the few captured-chapter gaps (06CB warehouse fight + endings, 06MB fence, 04K motel intro).
1. 06CB warehouse: what a sighted player sees of the blue blood trail (scan-highlighted drops? decals?) -> perception
   for the player (never the answer); verify the hidden deviants, new areas and hysteresis; capture the fight, the
   NO DISPARES / DISPARA endings and the other branches (abandon, failures) and describe them (coverage: 25 seen
   06CB sequences still undescribed).
2. Ghost heading in the scanner ("Traci Blue Hair": where she walks) and witness names a player can use (tube
   numbers / pole dancers instead of "EWitness 02").
3. "Salir" on the tracking timeline's first frame; control cue fires during the ghost ESCANEAR (harmless?).
4. Session-19 built items; flowchart Tab statistics. Then 07K (describe as it is played: capture.py running).

## SESSION 21 (2026-12-01) - "control is back" cue (camera director)

**Story position**: unchanged (06CB replays from chapter select: "INVESTIGA EL CLUB EDÉN" and "ABANDONA LA ESCENA DEL
CRIMEN" loaded several times, GUARDAR; 02K, 02C, 05M first checkpoints loaded for tests). Game launched directly
(DBH_LAUNCH=direct), speech_log_only.

- **New, VERIFIED**: features/control. After a cinematic camera or a level load, once the gameplay camera has the view
  AND the player has the character for 0.5 s, a chime ("control" cue) and "Tienes el control." (queued; 25 languages,
  translator agent). Engine signals (PATCH_TARGETS.md "Camera director"): CAMERA_DIRECTOR (class 0x106c) 4 camera
  layers (+0x530, x0x78, +0x10 = the camera a sequence pushed) and its player-input byte +0x894.
- First version used the camera alone; a side review and tests showed it early / false: 02K cue 5-8 s before Kara
  could walk, 02C a false cue in the gap between two cinematics, 05M two false cues. Test method: tap W / S each
  ~1.3 s and log the character's displacement against the cue (scratchpad movetest.py; free play = ~0.47 m per W
  tap). Final suite (5 scenarios, all pass): 02K cue ~1-2 s after Kara can walk; 02C no cue in the gap, one in the
  bar with Connor moving right after; 06CB car exit cue with Connor moving on every tap after it; "ABANDONA" load
  (was 60 s silent) cue 0.6 s after the load; 05M train intro no cue (Markus never free). None at start-up, for O
  (scan / objectives view) or the pause menu.
- Not yet checked: reconstruction / analysis close-ups, QTE / fight cameras, Markus' preconstruction.
- Fixed, VERIFIED (memory video, 06CB witness 00): reconstruction / memory-video timelines (MP_TIMELINE_01 /
  _TRACKING) no longer read their scrub key letters, running time and exit label: "LOCALIZA AL SOSPECHOSO. A. D.
  18:25:47. Salir" is now "LOCALIZA AL SOSPECHOSO". The victim reconstruction (MP_TIMELINE_01) shares the filter,
  not re-heard. tools/playtest/route_06cb_chain.sh still uses one Enter per memory (needs the two-step).

**Next (session 21 onward, in order)**
1. Update route_06cb_chain.sh for the two-step Enter, replay the chain, check the control cue around the memory
   videos and the reconstruction.
2. 06CB chain perception (session 20 item 1: ghost heading, area descriptions, 05M graffiti, warehouse blood trail).
3. Stale resumed-state description (endMissionFailedBeforeWarehouse at an "ABANDONA" load, seen again today).
4. Built, not verified: analysis-view hold release after 3 s full; session-19 items.
5. Flowchart world / friends statistics (Tab) not spoken. Then 07K.

## SESSION 20 (2026-11-30) - 06CB entrance blocker fixed; direct launch

**Story position**: 06CB replayed from chapter select again (checkpoint "INVESTIGA EL CLUB EDÉN", GUARDAR): Connor is
inside the club following Hank (start of the crime scene). Saves of the finished 06CB: saves/session19_06CB_end.

- **Fixed and VERIFIED (build 20261130-1610xx)**: the "second load" entrance blocker. Cause (measured with pose polls):
  after SALIR the car-exit animation keeps walking Connor for ~2.5 s after "SIGUE A HANK / B: ir" (placed on the curb
  at (36.5, -0.04, -3.3), stops at (35.2, -0.04, -2.3) when sBadMood starts). A go-to submitted during that step finds
  no path from any approach point; the straight steer then fought the step and left Connor in the street (y -0.10)
  behind an invisible kerb wall: W blocked for good (A/S/D still moved him). autowalk now holds a walk asked for while
  the game moves the character with no move key held, until they stand still 0.4 s (max 6 s; a cancel drops it).
  Test: B right after "B: ir" -> "held 1781 ms for the game's own move" -> walked to Hank -> followed him inside.
- **VERIFIED (build 20261130-163244)**: analysis two-step on the 06CB victim (3 clues: Enter aims "Bajo el retículo. Intro
  lo analiza", Enter analyses), twice; reconstruction two-step (Enter -> "Se ve el suceso. Intro lo analiza" -> Enter
  -> "LA VÍCTIMA FUE ESTRANGULADA"), Backspace leaves.
- **New, VERIFIED**: Enter in an analysis view with every clue done and "RECONSTRUIR. F" offered (MP_ANALYZEHUD_2D
  bHideReconstruct false, counter = total) turns off the clue and holds F: the reconstruction opened on the first try.
  Before, Enter re-held the analysed face clue's close-up for the full 30 s (view stuck, nothing said).
- Built, NOT verified: in an analysis view a hold whose progress stays full 3 s is released (close-ups of analysed clues).
- Fixed, VERIFIED: the victim view opened with two announcements ("Vista de búsqueda: 3 objetivos..." and "Análisis: 3
  pistas..."): the selection one is skipped when the reticle has targets. Still noticed: the reconstruction reads "A. D. ... 00:000. Salir" and the time "01:627" raw. CONTINUAR logged
  "resumed at state endMissionFailedBeforeWarehouse" for a 06CB start (stale flowchart state for the description).
- Steam busy on another machine (user, 2026-11-30): the game runs launched directly (SteamAppId env);
  tools/playtest/restart.ps1 -Direct or env DBH_LAUNCH=direct (load_checkpoint.sh passes the env through).

**Next (session 20 onward, in order)**
1. 06CB chain perception (replaces the removed hints; never the answer): the game's own words after each memory name an
   area (THOUGHTS_0601C_TRACI01-06: entrada, club, sala roja, sala azul, cuarto, puerta del personal) and the ghost
   "Traci Blue Hair" is already in People (walk to her, then People / Places nearest first = androids near her). Still
   missing what a sighted player sees: (a) the ghost's heading (which way she walks) in her scanner line; (b) where
   each area is (descriptions anchored on the TRACI0x objective keys, authored from captures of the club: the club
   Lua has no area zones, only zEBedroomHideout); (c) the 05M graffiti picture and the warehouse blood trail.
   Replay the chain from "ABANDONA LA ESCENA DEL CRIMEN" with tools/playtest/capture.py running.
2. No cue when control returns after a cutscene (seen again today: 45 s of silence after Hank's wallet scene until O).
3. Reconstruction view reads "A. D. ... 00:000. Salir" and raw times ("01:627"); CONTINUAR's resumed-state description
   used a stale flowchart state (endMissionFailedBeforeWarehouse) at a 06CB start.
4. Built, not verified: analysis-view hold release after 3 s full; session-19 items (choice "Detenido a N metros",
   B stops the look-around sweep).
5. Flowchart world / friends statistics (Tab) not spoken. Then 07K.

## SESSION 19 (2026-11-30) - 06CB memory chain played through (6 witnesses, player keys); warehouse reached

**Story position**: 06CB EDEN CLUB FINISHED (64 %, flowchart: chain -> warehouse -> fight won -> "NO DISPARES" by
default, both Tracis escape; Hank up, software instability up). Saves after the end: saves/session19_06CB_end. Next
chapter 07K (CONTINUAR). Earlier in the session: 06CB replayed from chapter select ("ABANDONA LA ESCENA DEL CRIMEN",
GUARDAR). The memory chain was
done (all 6 memories, no decoy), Connor and Hank are in the warehouse behind the staff door, objective "BUSCA UN RASTRO
DE SANGRE AZUL" (THOUGHTS_0601C_BLUEBLOOD) after the drops at "EStart Blue Blood" were analysed (WR400 serial). Saves
at that point: saves/session19_06CB_warehouse (both folders, cp -rp). Start-of-session saves: saves/session19_start
(CONTINUAR then loaded 07K's start: the chapter-select replays overwrite it). Game left running in the warehouse.

**Puzzle-answer audit (user, 2026-11-30: "the mod must not solve the game")**: the 06CB decoy witnesses were hidden
(from the level's Lua) and the helper named the right witness after each memory: a blind player never made the
deduction. Removed / changed:
- scenes/hide.txt: every witness listed again; only the witnesses' trigger zones (duplicates) and "slBlueTracy" (the
  warehouse deviant's locator, whose name gives her away among the stored androids) stay hidden.
- scenes/hints.txt: answers set to "-": the chain (BLUEHAIREDTRACI, MISSINGDATA, TRACI01-05), FINDLIEUTENANT (side
  window), 0501M REACH_ROOF (dumpster), BLUEBLOOD (blue tracy), the 05M graffiti hunt (FIND_THIS_GRAFFITI,
  LOOK_FOR_GRAFFITI, DATA_DOWNLOADED), HANKCLOTHES, 0601M SPARE. Navigation hints (objective names the place) stay.
- Assists find, the player acts: reconstruction (Enter plays to the next event: "Se ve el suceso. Intro lo analiza"),
  memory video ("Se ve al sospechoso. Intro marca su posición"), clue analysis / selection views ("Bajo el retículo.
  Intro lo analiza"; the second Enter analyses the clue the first aimed at). Connor's face scan (ESCANEAR) stays one
  press (its view lasts only while held, on the person chosen). Texts in 25 languages.
  VERIFIED: analysis first Enter aims + names (06CB victim). NOT verified yet: second Enter on the aimed clue after a
  drift (fixed after the first try picked another clue), reconstruction / memory video two-step.
- STILL TO DO, to replace what was removed: tell the player what a sighted one sees in the chain (each witness's area
  and facing, where the Traci's ghost walks after each memory; the game's own area words: entrada, club, sala roja,
  sala azul, cuarto, puerta del personal); describe the 05M graffiti picture and the graffiti passed; the warehouse
  blood trail. Until then 06CB stages 1-5 and the 05M trail are trial and error for a blind player.
  tools/playtest/route_06cb_chain.sh relied on the removed hints: it needs dev select (dev only) to drive tests.
- Blocker met while re-testing: second load of 06CB "INVESTIGA EL CLUB EDÉN": after SALIR (flecha derecha) Connor stands
  outside the entrance; B to Hank / the bouncer gives "path error" and steering is blocked ("SIGUE A HANK", no target).
  The first load of the session got in (how is not in the log). Find the way in (door zone? officer?) before testing.
- Also fixed (built, not verified): Enter on a person or object that "offers nothing" took a neighbour's drawn prompt
  even from 3 m (Enter on Victim performed the dead Traci's EXAMINAR): now only within 1.8 m.

**Verified in game (build 20261130, SPA)**
- Chain run 3 (tools/playtest/route_06cb_chain.sh = bot.py rules, player keys only): CONTINÚA -> witness 00 -> Hank
  talk -> rental -> SONDEAR -> memory 1 -> O after Hank's "solo hay que encontrar un androide que la viera" ->
  "Para el objetivo: EWitness (2)" -> pole witness 02 -> 08 -> 10 ("Witness10 (man left)") -> 18 -> 19 -> "UBICACIÓN
  DEL SOSPECHOSO ENCONTRADA" / "HUYÓ POR LA PUERTA DEL PERSONAL". Valid witnesses per stage (zone scripts + game):
  A 00, B 01 02 04, C 07 08 09, D 10 13, E 17 18, F 19.
- Witness 10 had failed in session 18 because the walk aimed at the tube's locator (1.5 m up) and went round to the
  back, where decoy 11's "PREGUNTAR A HANK" came up unnamed (sequence MaleWitnessRight = 11's model). Fixed: approach
  spots also match zones named <stem><letters><same number> (zEWitnessAndroid10 for slEWitness10).
- hide.txt hid witness 19, the only valid one for section F (OnTraciSpotted + DeactivateSectionE): unhidden.
- Hint BLUEHAIREDTRACI=ewitness (the first memory's finding is that key, not TRACI01); TRACI05=ewitness.
- O when the game shows no objective list re-suggests the place for the latest hinted objective (scanner::
  RepeatObjective): after Hank's scene O read only the countdown and nothing pointed anywhere (runs 1-2 failed).
- O is never silent: "Ahora no se pueden ver los objetivos" (+ "Los últimos: ..." when known) when the game shows
  nothing (O during Hank's line right after CONTINÚA).
- The memory-video tutorial is no longer followed by "Tecla: A." (mod tutorial replacements skip the key name).
- Translations: tracking_* , objectives_unavailable(_last), tuto memory video in all 25 languages (validator 24/24).

**Built, not verified**
- A choice that stops a walk more than 2.5 m short says "Detenido a N metros" (the offer may belong to something passed).
- B during the look-around sweep after a failed search stops it (Searching() counts the sweep; session 18 log case).

**Timing facts (06CB)**: CONTINÚA gives 60 s of game time; O works only ~16 s after it (Hank's line); HABLAR must come
by ~70 s after CONTINÚA (84 s failed). After memory 1 the hidden time runs ~5 min, then "TIEMPO RESTANTE: 59".

**Open (06CB end)**
- After the last memory: the view stays open on "HUYÓ POR LA PUERTA DEL PERSONAL" (Backspace leaves; Enter said
  "already found" - fine), Hank: "¡Sígame!", then nothing for 3 min. Objective FINDBLUEHAIREDDEVIANT has no hint:
  the place is "EGo Warehouse (2)" (staff door, ENTRAR flecha arriba). After ENTRAR Connor must walk through the
  corridor himself (no cue, no place): "Warehouse Door" (object) opens the warehouse ("REGISTRA EL ALMACÉN").
  Add hints: FINDBLUEHAIREDDEVIANT / TRACI06 = ego warehouse, then warehouse door; SEARCHWAREHOUSE = estart blue blood.
- Warehouse zones (extract/lua 00408_*): zEAndroidGroup01-04, zEBlueBlood (WAREHOUSE_BLOOD_TRACE_INVESTIGATED), zERa9
  (RA9 sign), zEMagazine, zEClothesRack01, zESearchAlley, zEStartFight (fight + endings), zELeaveWarehouse. Places
  list them; "Blue Tracy" locator at (-29.5, 0.9, -28.9). BLUEBLOOD: the search around "EBlue Blood" found no prompt
  and the scan view (right button) shows only the objectives: find how the trail is followed (read 00408_18 fully).

**Warehouse, played (2026-11-30)**: Enter on place "Blue Tracy" walked to the android lineup; a look hint "mantén Q
para mirar" (Actions view, Enter) revealed the Traci (0601C_sWarehouseAndroid05/DETECTION) and started the fight
(0601C_sWarehouseFight: "pulsa D/S", "LANZAR, pulsa D / DAR UNA PATADA, pulsa S", "pulsa S repetidamente", all spoken;
answered by qte.py --keys after the first "pulsa D" was missed), then "1: DISPARA. 2: NO DISPARES" (timed, default NO
DISPARES). The search toward Blue Tracy kept walking past the look hint (searches do not take look hints): the player
had to stop (B) and use the Actions view. Hints added (NOT verified as hints, the places were): TRACI06 /
FINDBLUEHAIREDDEVIANT = ego warehouse, SEARCHWAREHOUSE = estart blue blood, BLUEBLOOD = blue tracy.

**Next (in order)**
1. 06CB: replay the end with the new hints; a cue after the staff-door ENTRAR (walk the corridor: "Warehouse Door");
   the search could take a look hint at a place named after the person looked for; descriptions (captures).
2. Verify the two built items above.
3. Flowchart world / friends statistics (Tab) not spoken; no cue when control returns after a cutscene.
4. 07K.

## SESSION 18 (2026-11-29) - 06CB memory chain: tracking assist verified, decoy witnesses found in the Lua; stage D open

**Story position**: 06CB Eden Club is being REPLAYED from chapter select (checkpoint "ABANDONA LA ESCENA DEL CRIMEN",
popup answered GUARDAR = the replay becomes the story). Two earlier runs ended "MISIÓN FALLIDA" (Hank's hidden minute
ran out: 35 %, then the memory countdown: 40 %); the first failure is backed up in saves/session18_06CB_failed (both
folders, cp -rp). The game was left running mid-chain (stage D, countdown running only while in front); stop it
freely. 07K not started. Build 20261129-2032xx deployed (all changes below). Log of the first full chain:
dumps/s18_06CB_tracking_run1.log.

**How 06CB's second half works (measured this session)**
- After the crime scene a hidden timer runs; at its end "1: CONTINÚA / 2: DÉJALO"; CONTINÚA gives exactly 60 s of game
  time (game time only runs while the window is in front) with no objective shown. Route: tube "EWitness 00" ->
  CONECTAR -> "NECESITAS HUELLAS" (THOUGHTS_0601C_NEEDFINGERPRINTS) -> place "ETalk To Hank" appears -> "1: HABLAR"
  (ends the timer) -> objective EYE is set SILENTLY (no HUD; only O reads it) -> tube -> "1: PREGUNTAR A HANK" (Hank
  rents the Traci) -> "SONDEAR" (arrow up) -> "SONDEAR, mantén Q" -> hold W -> memory view.
- Memory view MP_TIMELINE_TRACKING: QDF_OnInitialize twice, QDF_addChunk {iChunkId, fStart, fEnd, iState: 0 locked,
  2 current, 3 done}, chunk bounds 0 .198 .397 .556 .692 .905 1; an unlabelled hold-LMB prompt over the android who saw
  the suspect -> QDF_dataFound + "HAS ENCONTRADO LA POSICIÓN..." + where she went (THOUGHTS_0601C_TRACI01..06,
  BLUEHAIREDTRACI); a witness who never saw her -> QDF_missingData + "EL SOSPECHOSO NO ESTÁ A LA VISTA" (MISSINGDATA).
  Tab leaves. After the first memory "ESCANEAR" shows her ghost (entity "Traci Blue Hair", ÚLTIMA POSICIÓN); Hank: "only
  a few minutes"; from stage 3 on a visible countdown "TIEMPO RESTANTE: 59 segundos".
- Witness androids: interactions slEWitnessNN, one set enabled per stage (stage 1: 01 02 03 21; stage 2: 05-09;
  stage 3: 10-15 + 22-26). Zone scripts extract/lua zEWitnessAndroidNN (tools/luadis.py -s): the ones with
  OnTraciSpotted / SwitchToSection handlers carry a time window (SetVariableFloat) inside one chunk: 01 .304-.388,
  08 .453-.553, 10 .569-.699 (section D), 13 .584-.688 (D), 17 / 18 .765-.82 (E); decoys have none (03 05 06 11 12 14
  15 16 19-26). VERIFIED: 00, 01, 02, 08 valid; 21 decoy. OPEN: 10 (window inside chunk 3) gave missingData at stage 3
  after 08 - find out why (the scrub? 13 instead? does 07 / 08 / 09 decide the next one?).

**Done and verified in game**
- Scanner skips entities parked at the world origin (People 15 -> 8 in the club; "Traci M 06" had walked Connor to the
  origin, where every go-to then stalled without moving him).
- features/reconstruct also handles MP_TIMELINE_TRACKING: "Memoria de vídeo. Intro la avanza..." on open; Enter holds D
  until the prompt is drawn (or the timeline stalls 1.5 s, then A back) and holds the prompt -> found (3 memories);
  Backspace holds the game's Tab -> view closed. QDF_missingData stops the scrub (seen once).
- PerformDirection gives the borrowed prompt selection back (Enter on "SONDEAR, mantén Q" right after the arrow had
  said "Esa acción ya no se muestra").
- Hints: FINDTRACI / EYE = ewitness 00, NEEDFINGERPRINTS = etalk to hank, TRACI01-04 / MISSINGDATA = ewitness (retries
  until the next set is enabled, then "Para el objetivo: EWitness (3)"); LASTPOSITION, TRACI05 / 06 = -.
- scenes/hide.txt (new; scanner Hidden(): raw names or prefix*): decoy witnesses + zEWitnessAndroid* zones. Places then
  held only "EWitness (2)" / "(3)" and Enter went to a valid one (stages 1-2).
- Flowchart: Tab reaches the game (world statistics), but the percentages are not spoken.

**Built, not verified**
- autowalk: a walk that never moved and is not in a doorway steps 1.2 m toward the target and walks again.
- Enter with nothing drawn looks around from any scanner view (was silent outside the Actions view).
- The objective helper's scan stays silent with no player (the flowchart said "Posición del jugador desconocida").
- dev command `pose NAME` (position + facing of matching characters).

**Next (in order)**
1. Stage 3: why witness 10 showed nothing; fix hide.txt / hints; finish the chain (stage E 17 / 18, TRACI05 "se ocultó
   en un cuarto", TRACI06 staff door, BLUEBLOOD, SEARCHWAREHOUSE: hints unknown). Drive one witness at a time
   (tools/playtest/react.sh, new: "PATTERN=>KEYS"; its fixed step order broke when a witness needed no Hank).
2. Translate tracking_view / tracking_found / tracking_missing / tracking_none / tuto_THOUGHTS_06C_TUTO_MEMORYVIDEO_PC
   into the 23 other languages (ENG + SPA only so far).
3. "Tecla: A." is still spoken after the mod's replacement of the memory-video tutorial.
4. No cue when control returns after a cutscene (the 60 s after CONTINÚA start silently); EYE objective set silently
   after the Hank talk (player must press O).
5. B pressed between two search attempts starts a walk instead of cancelling the search.
6. Flowchart world / friends statistics (Tab) not spoken.
7. 06CB descriptions (captures in shots/capture/06CB), then 07K.

## SESSION 17 (2026-11-29) - 05K played to its end (Luther joins); chase described in 25 languages; door-frame unstick built

**Story position**: 05K "Zlatko" FINISHED (39 %, flowchart: Kara and Alice run to the yard -> Zlatko closes on them ->
Luther kills Zlatko -> Luther joins Kara and Alice). Next chapter 0601C "Russian Roulette" (Connor) is the newest chapter
save: CONTINUAR loads it. Saves after the chapter end: saves/session17_05K_end (both folders, cp -rp). The game was
left at the main menu (build 20261129-152105 deployed: it has the prompts fix, NOT the autowalk / door-step changes
below - redeploy before testing them).

**What happened**: CONTINUAR loaded a 05K checkpoint written at the end of session 16 (13:52), already past
SAWENOUGHMEMORIES: Kara in the hall, objectives "ESCAPA / ¿¿RECUERDAS?? / BUSCA A ALICE", 4 min 5 s left (that
checkpoint is now overwritten by "05K ALICE FOUND"; session 16 had reached enough memories without noting it).
- B to Alice (objective hint): stairs route up, then path error -> steering at the stair head, "Atascado" (~30 s lost).
  B to "Door Alice Closet Door": "Detenido a 12 metros" in the corridor; B again: approach point 3 -> arrived; Enter:
  search attempt 1 found "ABRIR (Find Alice Cupboard Door)" and performed it -> cutscene 0501K_sFindAliceFree
  (no description yet: not captured).
- Stealth: "mantén Mayúsculas" (hold Shift to hide from Luther, 15 s, iBehavior 2 keyboard) - my Enter came after it
  hid; Enter with nothing drawn then re-searched the cupboard (already opened) and walked Kara out of hiding
  ("ESCÓNDETE: 14 segundos"), Luther spotted them -> chase (0501K_sChase). Fixed (below).
- Chase: QTEs "pulsa D / S", "pulsa S repetidamente", choices ("AL PASILLO, pulsa D / AL DORMITORIO, pulsa S",
  "PUERTA TRASERA, pulsa D / ABRIR PUERTA PRINCIPAL, pulsa S") answered by tools/playtest/qte.py --keys (dev
  stand-in for a player reacting to speech): all won after it started -> garden -> LUTHERHELPS -> LUTHERJOINS ->
  flowchart read ("ZLATKO. 39%. FINALIZADO...", 30 unlocked).

**Done this session**
- 25 scene descriptions for the chase and the garden ending (SEQ:0501K_sChase/*, SEQ:0501K_sFinalRunForrest/*,
  from shots/capture/05K 151624-152000), translated into all 24 languages by translator agents (validator: 24/24).
- prompts: after a search performs the place's action, the place is dropped (g_focusAt = 0, as when Enter performs
  the focus prompt itself); a door search keeps it. Built and deployed, NOT verified.
- autowalk: a walk that never moved, standing in a doorway (rooms::StepOut: within 1.2 m of a door point; paired
  doors give the axis), steps 1.2 m out on the player's side (facing::Nudge, 0.9 s of WASD) and walks again, once per
  destination. Built, NOT deployed / verified (the session-16 "Atascado in the big room door frame" case).
- autowalk: after a stairs route, once on the target's storey, a path error tries the approach points before steering
  (Alice in the closed cupboard). Built, NOT deployed / verified.
- tools/played.txt: 05K done.

**Blocked at the end**: NVDA's "Actualizaciones de complementos disponibles" dialog took the foreground after the
relaunch (game waits at the main menu: "game not in front"). Its buttons all have id 5001 in this NVDA version (no
5104); WM_CLOSE did nothing. Close it by hand.

**Later in session 17 (NVDA closed on the user's request; game deployed freely, user rule 2026-11-29)**
- **06CA Russian Roulette played to its end (60 %, Hank hostile, Amanda neutral)**, saves/session17_06CA_end. Verified:
  objective helper for chapter codes with a variant letter (KeyInChapter compared the code's LAST letter: every 06CA /
  06MB / 01KB objective was dropped) -> "Para el objetivo: Amanda, 46 metros"; scanner lists zLaunchDialogue<Name>
  zones under the name (Amanda is no entity until her talk); hints AMANDA, FINDLIEUTENANT (side window), BATHROOM,
  HANKCLOTHES (closet hank). Knock / bell / side window / climb in / analysis / wake / shower / shirt (arrows) / clothes
  all done with Enter, arrows, B.
- Found and fixed (built, deployed in build 163251, NOT yet verified): objectives.txt anchors were unscoped, so 03C's
  "CHECK ON HANK" description played in Hank's kitchen (now a THOUGHTS_<5-char chapter> key only fires in its chapter);
  a flowchart stops walk / search / steer (a photo search kept walking into the next chapter); a go-to that ends short
  after moving walks on (Connor holding Hank up stopped every metre; holding W worked); analysis aim keeps turning to
  the side an off-screen clue was first seen (Hank's heart: 60 steps failed, ~2100 counts right brought it in); props
  shirt / umbrella / ball / bag / crane.
- 06CA descriptions: 38 SEQ + @06CA in all 25 languages. Not described: the first garden walk talking heads (choices).
- **06MB Spare Parts (Markus, docks) in progress**: follow mode on the crew works on the ground; the container parkour
  is slow: "pulsa Espacio" prompts appear only at the right edge, the level's parkour points are numbered in route order
  ("Parkour Down 01 [41]", "Climb 03b [43]", "Down 02 [44]", "Jump 04 [51]", "Special Jump Moving [53]", "Climb 10b [73]";
  "...Crew" points are the crew's own), the go-to has no path between container tops ("Sin ruta" -> steer -> "Atascado").
  Reached the crew's level (y 10) near "Special Jump Big 02 Crew". Hints: INFILTRATE=marla (North's dev name).
  NEXT: a parkour route assist - B / objective target = the lowest-numbered [NN] point ahead not yet passed; on arrival
  face along the jump; say "salto" etc. instead of a bare "pulsa Espacio" (the HUD gives no verb: name it from the point
  name: Climb / Down / Jump). dev "select" said "Nada cerca" for Marla / Simon while they were listed (investigate).


**Even later in session 17**
- **06MB Spare Parts finished (36 %)**, saves/session17_06MB_end: parkour verified with "Subir / Bajar / Saltar, pulsa
  Espacio" (the game's own GUI_ACTION_CLIMB / GETDOWN / JUMP words, from the nearest zParkour* point; gameplay type 4)
  and walking the numbered points in order ([41]..[54], Special Jump Trucks, [72] [73] [74], [81]); preconstruction
  verified (3 sections, failures said, CALCULAR, route executed). Missed: the guard decision (a marker view with no
  reticle targets: now announced as marker_choice, built + 25 languages, NOT verified), the big-crate choice (timed out
  while I was away: John left behind -> alarm) and the 14 s "ESCAPA" to the fence (failed; North rescues Markus).
  06MB descriptions (37 + @06MB) written; translations running/landed (check validate_lang).
- Tutorials THOUGHTS_0801M_TUTOPREC01_PC / 03_PC now teach Enter / Backspace (25 languages, NOT verified).
- **06CB Eden Club in progress** (checkpoint attendBriefing, in the crime-scene room): victim analysis 3/3 verified;
  then "RECONSTRUIR. F" (hold F) opens a RECONSTRUCTION view (MP_TIMELINE_01, A / D scrub time, "0 de 1 sucesos
  analizados", the camera moves with the mouse; a hold-LMB prompt shows only at one moment of the timeline and hides
  while scrubbing). The mod has no reconstruction assist: NEXT build one (scrub until a prompt is drawn, stop, aim at it
  like the analysis view, hold; say the time "03:299" as seconds). The tutorials THOUGHTS_01C_TUTO_RECONSTRUCTMOVE_PC /
  RECONSTRUCTCAMERA_PC still name A / D and the mouse.
- Built (175242), not verified: analysis Enter falls through to selection clue spots once every scan target is done;
  props wallet / path. Hint INVESTIGATE=victim.

**End of session 17 (06CB Eden Club in progress)**
- **Reconstruction assist VERIFIED** (features/reconstruct): MP_TIMELINE_01 {addHighlight id/start/duration/state,
  setProgress, setHighlightState 'found'}; Enter holds D / A to the next unfound event and holds the left button on its
  prompt ("LA VICTIMA FUE ESTRANGULADA"); Backspace holds the game's Tab (scan code 0x0F; gesture's label lookup has
  no "Tab") -> "view closed". Opening it: "RECONSTRUIR. F" needs F held ~1.5 s and often only the 2nd press works,
  and not while the reticle sits on a clue prompt - NEXT: let Enter in the analysis view hold F when "RECONSTRUIR" is
  shown and no clue is left.
- 06CB so far: victim (3 clues + reconstruction), dead Traci (diagnose, analyse, reactivate: GRID prompts "mantén S /
  Q / E", interrogation choices + "DESACTIVACION INMINENTE" countdown), "BUSCA UN TESTIGO OCULAR ANDROIDE" (helper ->
  EWitness Android; CONECTAR at EWitness 00 -> "NECESITAS HUELLAS"), then "ENCUENTRA AL SEGUNDO ANDROIDE": the helper
  chose "Traci M 06" parked at (0, -5, 0) and the search looped "Detenido a 1 metro, abajo" (fixed: entities at the
  world origin are skipped, built 181xxx, NOT verified). Then the only interaction is slETalkToHank ("1: HABLAR"), and
  a walk to Hank stops "Detenido a 9 metros" - NEXT: find why (barrier / police tape?), talk to Hank, continue.
- The "OKA" points (EOKAScreens, EOKAChampagne) are look hints: the search walked around them without a prompt.
- Hints added: EXAMINETRACI. Saves: none after 06MB (06CB checkpoints in the live save).

**Next (in order)**
1. Redeploy (game stopped), CONTINUAR -> 0601C Russian Roulette with capture.py running; play it with player keys;
   describe its cinematics (0 descriptions so far).
2. Verify the three built items (search drops the place; doorway step-out; approach points after stairs).
3. 05K leftovers: describe 0501K_sFindAliceFree, 0501K_sChase start (mSPOTTEDBYLUTHER, mGOTODOOR*, Movie, mRUNCORRIDOR*,
   mCORRIDORTOBATHROOM*, mBATHROOM) and the hide (sNotSeen*) - needs a replay from saves/session14_after_tests
   (long) or the 05K chapter select; also the memory -> SAWENOUGHMEMORIES transition was never seen by a session log.
4. TV channel switch prompts (05K m_IF_HoldUp_*), objectives tutorial movement block (session 16 items 4-5).

## SESSION 16 (2026-11-29) - room/door planner rebuilt and verified; Enter/door fixes; 05K memory phase mapped

**Story position**: unchanged, 05K "Zlatko" reset branch, memory phase. Live saves still the 05K "obey your new
master" state (no run reached a chapter end: every run was stopped or left at the countdown). Replay with
`tools/playtest/route_05k_memory.sh --relaunch` (~4 min to the memory phase), then
`tools/playtest/route_05k_memories.sh [items...]` (new: walk, search, hold Q on look hints, follow-up prompts).

**Verified in game (SPA, 05K memory phase, 5 runs)**
- **Room planner** (features/rooms, rewritten): storeroom -> corridor (Store Door 01) -> big room (Big Room Door 01A)
  -> books, first try, in 3 runs; pipe room -> corridor (Store Door 02B) -> big room; big room -> corridor (Big Room
  Door 02B) -> downstairs. Fixes, each from a dump of the live zones (dev `zones`, `rooms`):
  (f) "Upstairs" was a door set (a shape at every door) joining every room to every other: zones with shapes at 4+
  door points are dropped; zones of the same area merged (same first word, or shapes within 0.6 m with no door between);
  "Zlatko's room" was dropped as a 'Z' trigger zone (now: 'z'/'Z' + capital only);
  zone shapes are thin strips along walls / corridors (not volumes): world::Zones(n) samples points inside each with the
  engine's own sampler (shape vtbl+0x3d0, re/NAV_RE.md 7);
  door points come in pairs across a door (A corridor side, B room side): a pair joins the room 0.8 m out on its A side
  and the one 0.8 m out on its B side (all 9 upstairs doors right); next to a door the player's room is the side she
  is on (the nearest zone point said "storeroom" in the corridor and the plan opened another storeroom);
  shortest walk (Dijkstra, distance + 2 m per door, doors announced lately cheaper, other phase families dearer)
  instead of fewest doors; doors tried on the route are left out of the next plan.
- (e) A door search performs the door it found, not another door announced meanwhile (3 other doors announced on
  the corridor, the big room's was taken).
- (c, partly) Enter on a door prompt during a door search: the door opens and the walk it was for resumes ("resuming
  the walk after it"; before, Kara stood idle for 2 minutes of the countdown).
- Enter on a prompt announced and since performed (won/lost) no longer searches for it ("was already performed";
  the search had wedged Kara in a door frame).
- Built, not verified: a hidden door prompt heard while walking to something else no longer takes Enter at the
  destination (at Alice's coat Enter searched for "ABRIR (Reset Front Door)"); the door detour names the door's own
  prompt when seen ("AL PASILLO" instead of "ABRIR").

**05K memory phase, what is known now** (flowchart memory nodes: DOORHOLE, ALICEBOOK, COATRACK, WHISKY, CRACKPIPE,
MONSTERSCELL, TABLET, TRAY, FIREPLACE, RA9, TV)
- Kara's name has 10 levels (THOUGHTS_0501K_MYNAMEISKARA01..10, "ME LLAMO KARA" at 10); the HUD readout comes after
  each memory: 1st 30 %, 2nd 50-60 %, 80 % ("Me llamo Kar") after 4-5. About 6 are needed; best run reached 80 %.
- Memories that worked: pipe (OBSERVAR, flecha derecha: first flash), Alice's book upstairs = "No Memory Books" in the
  big room (EXAMINAR, flecha abajo), hall mirror (look hint, then MIRAR flecha arriba), Alice's coat in the hall (look
  hint by it), whisky glass (look hint at the living-room table).
- No memory: RA9 (OBSERVAR, exit OBSERVAR flecha arriba), upstairs fire (COMPROBAR + COMPROBAR flecha abajo),
  living-room fire (COMPROBAR flecha arriba), front door (ABRIR: "door closed" clip), TV (ENCENDER: History channel
  plays; sequences m_IF_HoldUp_* suggest a hold-up channel switch, never prompted), "No Memory Basement", "Alice Book
  Living" (no action), living-room library look.
- Order / state matters: the whisky gave nothing in one run and a memory in another (after the coat); the coat's look
  hint did not appear in the last run (after hall mirror + front door). Not understood yet.
- Bath mirror (upstairs bathroom): not reached - the bathroom's corridor door is a "Lost" door; reach it through the
  pipe room's door 03 ("sDoorStoreToBath").
- The countdown runs only while the game is in front; it pauses in some interactions (QDF_pauseTimer) and stood at
  "1 segundo" while the objectives tutorial was up.
- HYPOTHESIS: the objectives tutorial ("hold RMB", spoken as the O instruction) blocks Kara's movement until RMB is
  held (WASD did nothing; after O she walked).

**Next (in order)**
1. 05K: reach SAWENOUGHMEMORIES: try pipe -> books -> bath mirror (via door 03) -> hall mirror -> coat -> whisky, and
   the shotgun ("Memory Back Shot Gun", bedroom); log the HUD level after each; then the escape (hide / bathroom
   android / bear / chase).
2. Verify the built items above (passing door prompt, door label).
3. Kara wedged in a door frame ("Atascado" every walk, 05K big room door): autowalk could step back along the door
   normal before retrying.
4. TV channel switch prompts (05K m_IF_HoldUp_*): find how the game asks for them (no GLOBAL_ACTION_01 init, no AS3
   call while watching; Frida on the mod's OnTrace showed nothing).
5. The objectives tutorial: if it blocks movement, say so ("the game waits until you press O").

## SESSION 15 (2026-11-29) - 05K basement blocker solved (stairs routing), countdown spoken, reset branch played out

**Story position**: 05K "Zlatko", reset branch. Played to its end once: the 10-minute memory countdown ran out ->
"Kara remains reset" (flowchart LOSETOOMUCHTIMERECOVER, KARAREMAINSRESET, 21%), next chapter 0601C "Russian
Roulette" unlocked. That save is in saves/session15_05K_remains_reset. The live saves were then RESTORED to the
05K "obey your new master" state (saves/session14_after_tests + session14_checkpoints_folder, chapter file times
rebuilt, Zlatko newest) and replayed twice more to the memory phase; the game was stopped mid-countdown (no
checkpoint is written in this branch before the chapter ends). **Steam Cloud re-adds chapter saves that a restore
removed** (0601C came back at launch and CONTINUAR loaded Connor): after a restore, also make any newer chapter file
older than the one to resume (touch -d), see CLAUDE.md.

**Verified in game (SPA)**
- **Basement -> living room with one B** (3 runs): no engine path from the basement to Luther. Cause: navmesh
  blockers left by the designers ("zblocker Stairs (DET-88808)" on the landing, a gap at the stair head) - Kara can
  walk through, the planner cannot. autowalk now (1) on no path to another storey walks the level's "...Stairs..."
  zone shapes in height order, then the target storey's zone point at the stair head; (2) when steering is the
  fallback, retries a go-to every 1.5 m walked (path probe) and hands back to it as soon as one finds a path; (3)
  steers through the stair head and then a zone point on the target storey 1.5-6 m on the way (StepPoint). Logs:
  "stairs waypoint i/n", "steering by", "path probe", "path found after steering".
- **Fall off the level (fixed)**: a door search for an upstairs door ("Reset Back Door") from the basement walked
  to a point on the basement floor below it; the go-to pushed Kara through the wall and she fell (y -10000). Doors
  never use the "high target" search projection now; autowalk stops if the player drops 3 m below both start and
  destination ("player falling").
- **Door detour with the torso**: one B to "Reset Storeroom Bust" -> "Sin camino; primero abro ABRIR (Reset Door
  Bust)" -> door opened -> resumed -> arrived. (A stale stairs route from an earlier walk had disabled the door
  search: g_via is now cleared per walk.)
- **Countdown**: GLOBAL_BREAKOUT_TIMER is read from its whole-time fields ("-00:09:59"; the flip-clock digit texts
  are dropped): "TIEMPO RESTANTE: 9 minutos 59 segundos" when it appears and on RMB objective review ("9 minutos 19
  segundos"). New strings minutes / seconds (plural).
- **Distorted text**: Kara's name coming back ("M# #@m3*5 &a@.r+", THOUGHTS_0501K_MYNAMEISKARA01..10) is said
  "Texto distorsionado, legible al 30 %" (+ the letters once 60 % legible). New string glitch_text.
- **Objective hints**: BRINGTRAY -> Reset Plate, DISMEMBEREDANDROID -> Workshop Bust, MPMEAL -> workshop tray,
  THOUGHTS_0501K_MYNAMEISKARA* -> no target (new hint syntax KEY_PREFIX*=-). The reset blockers open once Kara holds
  the plate (the walk upstairs then works first time).
- Dev: "dump" logs item positions.

**Tutorials and objectives (user, 2026-11-29: tutorials must teach the mod keys, not the mouse)**: the mod had read
"MANTÉN PULSADO EL BOTÓN DERECHO DEL RATÓN PARA CONSULTAR TUS OBJETIVOS" verbatim (and the test script held RMB).
Now: **O** (reserved from the game) holds RMB 3 s so the game's objectives view (objectives, threats, countdown)
is read - verified ("SIRVE A ZLATKO"); a new **Objectives review buffer** (Ctrl+Left/Right, Ctrl+Up/Down) keeps
every objective list and countdown readout - verified; 17 loc tutorials teach the mouse, 15 have a `tuto_<loc key>`
replacement in mod/lang spoken instead of the game text (GLOBAL_TUTORIAL_01 + the key from its QDF_setText) -
built, NOT verified (the 05K objectives tutorial showed only once, after a long idle); not rewritten yet:
THOUGHTS_01C_TUTO_RECONSTRUCTCAMERA_PC (no reconstruction support) and THOUGHTS_0801M_ALARMMP_PC (chapter not
reached). Also verified this session: Enter on a just-announced prompt that hid (Kara turned) searches for it and
performs it (05K plate, one Enter); a look hint after a walk keeps the walk target ("keeping focus 'Luther'").
Prompts no longer name the mouse (user: "Mouse is a no go"): "COGER (Reset Plate), pulsa Intro para girar en
sentido horario", "MIRAR (...), flecha arriba" (verified, SPA); all 25 languages; TRANSLATING.md rule.

**Built, NOT verified** (deployed at the end; test next session in 05K): a look hint ("mantén Q para mirar")
performed by Enter after a walk keeps the walk target, and is not taken again in its place for 60 s (it hijacked
Enter at the plate and the tray every time); Enter on a just-announced prompt that has since hidden (Kara turned)
searches for it (by its engine action, else by the target it names: AnchorNamed); a door detour whose door is out
of reach opens a closed door next to the player first (storeroom -> corridor -> big room: NearDoorLocked; door keys
include GUI_ACTION_TO* "AL PASILLO", "AL TALLER"); prompt-search word matching ignores "memory", "reset"...

**05K reset branch, how it plays** (for the next run): Luther's talk (look hint near him, or automatic) gives the
plate; an RMB tutorial ("MANTÉN PULSADO EL BOTÓN DERECHO...") can wait for the player to hold RMB; plate -> Zlatko's
workshop upstairs ("DEJAR (Reset Workshop Tray)" shows only while walking toward Zlatko); torso "Workshop Bust" ->
"Reset Door Bust" door -> "Reset Storeroom Bust" table; then the countdown (10 min) and the memory search: "No
Memory ..." places give OBSERVAR prompts (Pipe recovered a memory; RA9 only showed the scrawl); "No Memory Bedroom"
disappeared after use; Alice is behind "Door Alice Closet Door" (-4.79, 7.6, -6.61), "No Memory Alice Closet Door"
had no prompt without memories. Walkthrough: recover memories (coat rack, mirror, Alice's book, fireplace, TV, door
peephole, pipe, RA9...) before the timer, then find Alice, escape.

**Later in session 15 (verified in game, SPA)**
- Objectives tutorial spoken as the mod line ("Pulsa O para oír tus objetivos y, si hay una cuenta atrás, el tiempo
  que queda..."), not the mouse instruction. O reads the countdown also while the timer movie stays up ("6 minutos 8
  segundos" ... "46 segundos"). Enter performs "pulsa Intro para girar..." rotations. Near-door step opened the
  storeroom's corridor door. "The stairs route did not move the player; dropping it" lets the door search run.
- 05K memories: recovered by holding Q (the game's look key) on the look hint near the object: whisky glass (living
  room table), coat rack (hall corner) - each advances Kara's name (30 % -> 40 %). No memory from: the "No Memory
  Pipe" OBSERVAR (plays the pipe clip, no memory), RA9 OBSERVAR (Kara stares at the scrawl until its exit prompt
  "OBSERVAR, flecha arriba"; the countdown pauses meanwhile), fireplace COMPROBAR (clip mIFSleptSquat: depends on
  03K), front door ABRIR (Kara stands at the closed door). Flowchart memory nodes (MENU_FLOWCHART_05K_*): DOORHOLE,
  ALICEBOOK, COATRACK, WHISKY, CRACKPIPE, MONSTERSCELL, TABLET, TRAY, FIREPLACE, RA9, TV; then SAWENOUGHMEMORIES ->
  SEARCHFORALICE. Three runs ran out of time (0-2 memories): mostly lost walking between closed storeroom doors.
- Tools: tools/playtest/route_05k_memory.sh (CONTINUAR -> memory phase, ~4 min, player keys + dev select),
  look_at.sh (walk, search, hold Q on the look hint, perform the exit prompt).
- Saves: still the 05K "obey" state (no chapter end was saved: runs stopped before it).

**Room/door planner (features/rooms, built this session)**: rooms = room script zones, doors = engine door points
joining every room within 2 m; breadth-first route; OpenDoorLocked opens the route's first untried door (toward the
nearest stairs zone when the target is on another storey); door families ranked by the door prompts announced lately;
the reachable room nearest the target when its room has no door; dev "rooms" (graph) and "plan x y z".
Verified: storeroom -> corridor -> big room doors opened in turn (TV, books reached; books memory: name 60 %).
Problems left: (a) door families are not a clean phase signal ("Lost Bed Door 01A" also opens in the memory phase;
the preference drifted to "Lost" and picked "Lost Big Room Door 3A", which does not open); better: prefer door
points whose prompt actually won (iwin) or that are interactive now; (b) the door search sometimes cannot path to
the door point itself ("no path to the door ... itself: no detour"); (c) the player's Enter during a door search
performs any door just announced; (d) downstairs from the big room: built fixes (doors before trail, nearest
reachable room) not verified. Memories so far per run: books (+TV?) upstairs, whisky + coat rack downstairs; the
countdown pauses during interactions; never more than ~3 memories in one run yet.

Later: doors come in pairs (one point per side, "...01A" corridor / "...01B" room): the door search now first stands 1 m from the door on the player's side (built, not verified); door points whose prompt was announced rank first in the plan. Still seen: (e) a door search performs another door prompt "just announced" meanwhile (storeroom 02A instead of the big room door); (f) the corridor is split into overlapping room zones joined only by doors, so routes between corridor zones go through unrelated doors - consider merging room zones whose shapes overlap within 0.6 m when no door point lies between them.

**Next for 05K (in order)**: (0) fix (a)-(f) above; (1) the room/door planner for houses (first version done, see above): room zones ("Storage", "Zlatko's room", "Corridor +
Stairs", "Hall", "Basement"...) as nodes, engine door points ("No Memory Store Door 01B" = AL PASILLO,
"... 04A" = AL TALLER...) as edges between the two rooms nearest their sides; a walk with no path plans the door
sequence and opens each door in turn (today's door detour handles one door at a time and wastes ~45 s per wrong
door); (2) then play the memory phase to SAWENOUGHMEMORIES and the escape (hide / bathroom android / bear / chase).

**Open (session 15)**
1. Verify the built-not-verified items above (05K replay: restore saves as described).
2. Actions view entry "COGER (Reset Plate)" made the search walk to "Reset Hokami Window Front" (wrong anchor).
3. The Enter / look-hint / search interplay in 05K is still confusing for a player (several Enters needed);
   "Detenido a 5 metros" at the plate before Luther's talk (blocked by the scene, not said why).
4. Descriptions: 05K reset-branch (27 SEQ entries) written from shots/capture/05K and translated to 24 languages
   (validator complete). Translator notes to review: SWE "bål" (torso) may be heard as "bonfire"; ITA "torace".
5. Timer: only spoken when the game shows it; consider a periodic reminder (each minute) while a countdown runs.

## SESSION 14 (2026-11-29) - descriptions of every capture, 25 languages; coverage tracking

**Descriptions written from all captures** (shots/capture, ~13,000 frames): ENG.txt went from 96 to 212 entries.
New: 05K complete (@05K intro, gate, house, cellar, machine, reset, cells: 41), 05M (+41: station hall, graffiti
scans and palm images, rooftop / repair-shop / derelict-building route previews, docks, crane, inside the ship:
locker, flashlight, locked doors, machinery hall, fall), 05C (+15: food truck, apartment door, pigeon flat, fake ID,
bird seed, Hank's stay/leave), 06MA (+17: welcome circle, North, Simon, Lucy's nook, barrels, empty CyberLife
crates, dying android, Simon's plan), 04K (+2: motel reception). Drafted by agents from the frames, reviewed;
captures 01KB-03K predate sequence logging (subtitle anchors only, already described).
Skipped on purpose: crowd extras (CARL_sPBY*, JERICHO_sPBY*), idle loops, camera / FX / black / loading clips,
main menu (9999X), repeated cuts, 128x64 texture videos, Hank's background routine clips in 05C (frames show only
Connor). Translations: all 24 languages localised by native-translator agents (idiomatic, not literal; existing
lines reviewed too).

**Coverage tracking (new)**: `python -I tools/coverage.py` writes COVERAGE.md: per chapter played / capture frames /
descriptions / story sequences seen of total / seen but not described, plus the list of story sequences never
seen (other branches, missed paths). Hand data: tools/played.txt (update it when a chapter is played). Chapters
played before sequence logging (01C 01MB 02C 03M, and 01KB-03K captures) show "-": replay with capture.py.

**Fixed**
- `SEQ:0401K_sMWhereAreYouGoing/WAITME01` could never fire: the engine names it `DETROIT_sMWhereAreYouGoing`, and
  sequences::Short strips `DETROIT_` (no chapter part), so the key is `SEQ:sMWhereAreYouGoing/WAITME01` (renamed in
  all 25 files). NOT verified in game. The other 04K SEQ keys (ConnorOpenRoom, SCStartAtMotel, SCHideMotel,
  SCCaughtCrosswalk01Motel, CHIntro, CHGameOver, SCPeopleMover x2) were never logged under those names: check them
  when 04K is replayed (they may also arrive without the 0401K_ part).
- capture.py captured the mod's own "scenes: video VID:..." / "scenes: sequence SEQ:..." (description fired) lines
  as new events (VID:VID: keys in 05M / 06MA indexes); patterns now skip them.
- 06MA North/Josh/Simon description re-anchored on Josh's welcome line ("North." is too short: 1 anchor of 25).

**Timing audit (all 191 descriptions that fire in the captures)**: each checked against the frames from its fire
time on (agents, scratch tool audit.py). 33 reworded or re-anchored, 3 dropped (05C Hank background clips, 05M
N02SUCCESSN2), all re-localised in 24 languages. Root cause of most early-chapter misfires fixed in
tools/scenes.py anchors: text owners are now counted over ALL languages (the runtime matches any language: a Czech
"No?!" fired 02K's dinner description on Kara's "¡No!"), and chapter scopes no longer admit texts shared with
other scenes of the same chapter ("It's all your fault!" fired Alice's death description during the dinner);
variants of one line (PC / FA takes, WAKEUP / WAKEUPSEC) may share. 03K Kara wake-up and 05K Zlatko chit-chat
now anchor (they never fired). 02K dinner rage split: RAGE01V2 (table) and RAGE02 (Todd goes after Alice).

**Verified in game (2026-11-29, SPA)**: 06MA replayed from chapter select: opening @06MA, Josh welcome (re-anchored
subtitle), SEQ IntroJericho DISILLUSIONED / CONT, objective SETTLEIN: all fired at their moment and were spoken
in order. Two chapter-load bugs found and fixed (build 20261129-045509): (1) a finished chapter replayed from
chapter select said only its title (the flowchart states give the last reached state, "endPlan"): the focused
checkpoint ("Var: 06MA_start" in the focus class) now decides (scenes::NoteCheckpoint), cleared by the next
states (CONTINUAR); (2) chapters with alternative openings: 04K starts at startInMotel / startParkingLot /
startInSquat, so its motel text is now "@04K:startInMotel" (title + description, verified) and "@04K" is the
title only. Also: chapter titles are cut at "。" too (CJK resumes spoke the whole opening).

**Open (session 14)**
1. SAVE (RESOLVED): CONTINUAR loaded 01C after I restored Default-cv1-sv7 with a plain copy: CONTINUAR follows the
   newest chapter save by FILE MODIFICATION TIME (Game/Chapters/*.qdsav); the copy gave all of them the same
   time, so "0101 Hostage" won. Rebuilt the times (Zlatko newest, 01:12 like Checkpoint.qdsav): CONTINUAR ->
   05K obeyYourNewMaster again (verified). Replaying chapters with GUARDAR changed no save file. Checkpoint.qdsav
   (Checkpoints-cv1-sv7) is zlib after a 4-6 byte header and names its level ("nodes._0501K_ZLATKO").
2. SEQ:sMWhereAreYouGoing/WAITME01 (04K Connor at the reception) not heard yet (needs 04K played to Connor).
3. Unverified 04K SEQ keys (above); 05M StrangeShape (no second figure in the 2 s samples).

## SESSION 13 (2026-11-28/29) - 05C and 06MA done blind, 05K in progress; all 25 languages; follow mode

**Story position**: 05K "Zlatko" (Kara), branch "Kara is reset" (state obeyYourNewMaster, CONTINUAR resumes there):
Kara in the basement after the memory reset, objective "SIRVE A ZLATKO. REÚNETE CON LUTHER EN EL SALÓN".
**BLOCKED**: the engine finds no path from the basement to the living room (every walk to Luther fails; door detours
to "Door Basement Workshop" / "Reset Front Door" show no prompt); W by hand moved Kara 5 m, then she stopped at a
wall corner facing "MPWall Stairs". Next: find the basement stairs (zones / locators near (-2, 0.2, -6); an MPWall
is Kara's mind-palace wall), then the reset branch (walkthrough, powerpyx zlatko-walkthrough-100): living room ->
Luther -> tray from the coffee table to Zlatko's workshop upstairs -> android torso to the storage room -> recover
memories by examining objects (coat rack, mirror, Alice's book, fireplace, TV, door peephole, any basement cell...)
before the timer -> find Alice (small room at the end of the upper corridor) -> escape (hide, bathroom android,
storage room bear) -> back door. The successful escape from the machine (not achieved this time): look down-left
(red cart: hold + push up) and up-right (GREEN cable, not yellow: mash, then the quick "pulsa D" press). I pulled the
yellow cable, then missed the 1 s follow-up "pulsa D" (my test loop's reaction, not the mod), so Kara was reset.
Chapters this session: 05C "El nido" ended in the branch "Rupert not found" (25%: Hank's timed stay/leave choice
defaulted while I was still on the fridge; clues done: fake ID, bird seed); 06MA "Hora de decidir" COMPLETED blind
(70%: intro choices, North talk, fire barrel, Lucy, empty crate -> CyberLife address, plan with Simon); 05K
started. Chapter order after 06MA here: 05K.

**Verified in game this session**
- Talk options "HABLAR" (X0000X_SYSTEM_CHOICEGROUP_PC_CHOICE_TALKTO): the game's lookup answers
  "[LOCALIZATION_ERROR]"; game/loc treats that as unknown and the drawn text is used.
- People list without props: magazines, body parts, cars, doors, pigeons, coats, couches, curtains, cables, books
  (scanner PropName word list; HYPOTHESIS for a structural test: real characters own a locomotion component).
- Zone noise of 05K's state machine filtered ("Game Over Hall", "Meet Doubt Choice"...).
- A door that is itself the destination is not detoured around (05K Intro Door: LLAMAR found and performed).
- Follow mode: B on a person keeps walking after them when they move on (Kara trailed Zlatko from the hall to the
  basement with one B); ends on a prompt / choice, B, W A S D, or 30 s without movement.
- Objective helper: new objectives inside an objective summary are taken ("SIGUE A ZLATKO" -> Zlatko); objectives
  that arrive during a walk are kept for after it (built; the 06MA "PROPONLE UN PLAN A SIMON" case was the reason).
- Descriptions fire: 05C food truck intro (2) and 06MA chapter / settle-in / Lucy (3). Translations of all
  descriptions and strings in 24 languages (validator), heard only in SPA so far.
- Enter logs why it did what it did ("keys: Enter (precon, analysis, markers, prompt)"; ignored / menu cases).

**Built, NOT verified**: follow pauses while dialogue plays (6 s after the last subtitle) and its re-walks are
silent; people reached within 2 m through approach points; outer 2.5 m approach ring; running percentages said in
steps of 25 (Zlatko's reset gauge spoke "/ 52%" every second); "Watch..."/"OKAMI..." look spots; hints
THOUGHTS_0501C_LASTSUSPECT=door knock, THOUGHTS_0501K_ENTERMACHINE=meet platform; walks stop only for shown
choices (was: hidden NPC talk options set their text and cancelled the walk to Lucy).

**Open (session 13)**
1. 05K basement navigation (above). Two Enters in 05C did nothing and logged nothing (before the Enter logging):
   watch for "keys: Enter ignored".
2. Timed investigation (05C) and short QTE windows: the game's timers are tight for a listener; consider the
   game's own difficulty / speech brevity, never auto-perform (QTE policy).
3. Corrupted text spoken as is: "M# #@m3*5 &a@.r+" (Kara's "MY NAME IS KARA" glitch, THOUGHTS_0501K_MYNAMEISKARA05);
   the helper then chose "Coat Kara" for it (needs a no-target rule for these thoughts).
4. Relationship HUD comes as two events ("NORTH. sube", "NEUTRAL"; "ALICE", "CONFIANZA"): join them.
5. Scripted short prompts not performable later remain in the Actions list (05C "ESCANEAR (Target Hank)" after the
   scripted moment): stale labelled actions.
6. Walk end messages during cinematics ("Atascado" as Lucy's scene started).
7. 05C chase / rooftop (CHASEGHOST route choices) and the attic never reached (branch skipped): replay 05C when its
   flowchart checkpoints are available.
8. Descriptions still needed: 05K (all), 05C apartment, 06MA conversations; key names in some translations need a
   native check (HUN/TUR Page Up..., ARA Shift, SWE Enter); French AZERTY (W A S D named as is).

**Tools this session**: tools/validate_lang.py (+ --missing CODE), tools/TRANSLATING.md (rules for translators),
tools/playtest/watch.py (follow the log like a listening player; stops on choices / prompts), mod/src/MAP.md (which
module owns which key / behaviour), dev command "players".

## SESSION 12 (2026-11-28) - 05M "Jericho" COMPLETED blind (75%); 05C "El nido" started

**Story position**: 05C "El nido" (Connor), its first seconds: Hank at a street food stand in the rain, first prompt
"ABRIR, mueve hacia derecha" (objective RECONCÍLIATE CON EL TTE. ANDERSON). CONTINUAR should now load 05C (not
checked). 05M was played to its end with player keys (rest of the chapter after the session-11 checkpoint):
Qr Code 05 + dumpster + roof, preconstruction 1, roof drop, Qr Code 08, preconstruction 2, office graffiti Qr Code 09
(the anamorphic one: B to the zone "QRCode 09Industry" = the viewing spot, EXAMINAR, 1 symbol), "Out George Room"
(MOVER down arrow, mash S, hold Shift + mouse up), boat reveal, "Try On Cat Walk" (look hint Q), "Walk On Crane"
(SALTAR up arrow, S), crane ladder (Enter search -> SUBIR), "Walk On Crane Jog Search", "Way On Crane" (SALTAR
left arrow), into the ship (AGARRAR up, S), flashlight (door composite, EXAMINAR up, RECOGER down, mash D), "Boat
Jump Hole" (INCLINARSE Q + hold A), machinery door, "Boat Fall Into Android QG" -> catwalk collapse, LEVANTARSE,
COGER right -> meeting the people of Jericho -> chapter end flowchart (read), Enter -> 05C.
Replay up to the office door: tools/playtest/route_05m_prec.sh [--relaunch] [--from 1..7] [--stop-after ...]
(player keys only; checkpoint at the parking entrance). Steps 1-4 and 7 verified by the script this session.

**Open (session 12)**
1. Built, NOT verified in game: no-path steer stops at a way across ("DEJARSE CAER: un paso en el camino"); door
   detour skips "Locked" doors; after a rewind that hides the routes, a forward step with the preview key; Enter right
   after Tab waits for the aim (preconstruct); restoring the player's selection after an auto-performed composite.
   Run route_05m_prec.sh --relaunch (it checks the drop at step 5) and a preconstruction with a failed route.
2. Objective helper chose "Discover Jericho Boat" (main objective FINDJERICHO, 24 m) on an objective review while the
   sub-objective (next graffiti) was current: sub-objectives should win.
3. Scanner: "Magazine GPSubway" and "Marla" listed under Personajes on the ship; "Change Wind Parameter" listed as a
   place. 05M magazine (Magazine Boat) not reached: no path, door detour circled closed / locked cabin doors.
4. Prompt names from the nearest locator are sometimes wrong ("LEVANTARSE (Flash Light)").
5. Chapter-end flowchart: say that Enter continues.
6. Descriptions still missing in 05M: sPushDumpster2, sClimParkingCarRoof (no frames captured), and all of 05C (only
   @05C written). tools/playtest/capture.py was running from the crane on: shots/capture/05M + 05C.
7. Only ENG and SPA lang/scene files (release blocker, rule 19).

**Preconstruction (features/preconstruct.cpp, verified twice in game)**: MP_TIMELINE_PRECONSTRUCT traces
(addChunk / highlightChunk / setProgress / onShow / onHide) + the selection view's route locators (slPrec2_N01_Fail
/ _Succ ...; slPrec3 starts at N00). On open: "Preconstrucción: tramo 1, 2 rutas. Tab elige una ruta, Intro la
previsualiza (mantiene D), Retroceso rebobina." Tab: "Ruta 1 de 2: delante a la derecha, 5 metros, 1 metro más
arriba" (world position of the locator from Markus, nearest first; never says which works) and aims at it
(analysis::AimLocator, the selection centring split out as CentreOn) -> "Apuntada. Intro la previsualiza." Enter
holds the preview key until the timeline stops / the next section shows / a failure thought shows; failure: the
game's reason is read ("SERÍA DEMASIADO INESTABLE", PRECFAIL01-06) + "Esta ruta falla. Retroceso rebobina; Tab elige
otra." Backspace holds the rewind key until the section's routes show again. Next section: "Tramo 2: 2 rutas".
After the last: CALCULAR (Enter), EJECUTAR (Enter). The timeline's timer text is not spoken (its key letters are
read as the keys). Keys D / A are taken from the timeline's letters (rewind first) - HYPOTHESIS for other layouts.

**Other fixes this session (verified unless marked)**
- Descriptions: SEQ:0501M_sShowL2Tuto/Movie_2 was the clue-hint tutorial clip (plays at load and at every hint),
  not the station hall: the hall description moved to SEQ:0501M_sTrainLeaveStation/Start. Keys fired while a level
  loads stay fired after it (no second reading).
- Checkpoint loads inside a chapter: "Jericho" + @05M:continueTrail (where you resume) instead of the train opening
  (the last reached flowchart state; resume descriptions "@<ch>:<state>", else the title alone).
- Enter: a prompt announced after the objective helper's / player's choice wins over walking to that choice
  (PRECONSTRUIR after "Qr Code 08" chosen); the clue hint never counts as "the scene's next step" after a walk
  (roof EXAMINAR took two Enters); the clue hint never takes "just announced" from a real action.
- Performing a prompt stops a straight-line steer (it kept detouring inside the Qr Code 08 symbol view).
- A straight-line steer stops at a way across drawn on the way (DEJARSE CAER, climb, jump...): "<prompt>: un paso
  en el camino. Intro lo hace." (built; route step 5 checks it)
- Hold marks are cleared however a hold ends (a Backspace-closed view left one; the dumpster's composite mouse-down
  in the reused prompt slot was then skipped).
- Symbol counter spoken as it rises ("1 de 3"); clue hint no longer named after a random nearby locator.
- Descriptions (ENG+SPA) for the preconstruction previews and runs (sPreconstruct2 / sPreconstruct3 clips).

## SESSION 11 (2026-11-28) - 05M: escalator passed, graffiti 2-4 solved blind

**Story position**: 05M "Jericho", across the first roof gap (preconstruction done; see below); before that: behind the street fence, Qr Code 04 done ("PISTA ACTUALIZADA"); the helper names
"Qr Code 05" (26 m, behind right, up: zQRCode05RoofFromParking (-54.51, 0.49, 44.93), junkyard / parking). The
05M checkpoint is now at the bottom of the station escalator (CONTINUAR). Replay: tools/playtest/route_05m_qr4.sh
--relaunch (~8 min: Qr Code 02, 03, 04 with player keys only; route_05m_qr2/qr3.sh are its first parts).
Walkthrough (gamerguides chapter-13-jericho, powerpyx jericho-walkthrough-100, gamepressure z2aee7), next steps:
junkyard (optional dead android in front of a white car, left of the entrance), graffiti 5 (head-shaped: scan the
first clue), pull the blue dumpster to the wall and climb to the roof, scan 2 symbols from the roof, preconstruct
(R2 equivalent) a path across the gap + wall jump, yard (red spark-plug painting), graffiti 6 (advert on the tall
building), preconstruct again (left wall, ladder) to the door, office: line up a pillar with the wall so the symbol
reads as an X (last graffiti), hole in the wall, bridge collapses (backtrack), crane (railing left, stairs, ladder,
jump into the water), ship: ladder, door, flashlight in a wall case, corridor, yellow door left, catwalk collapses.

**Escalator blocker (session 10) solved**: the blocker zones were gone; B failed because the engine path from the top
of the UP escalator never moved Markus. W along the left (down) escalator works. Autowalk now steers at a target on
another storey when the walk never got going (built, NOT verified: the checkpoint starts below the escalator now).

**Session 11 verified in game**
- Aim assist in search views: settled readings, per-axis gain, recovery when the target slips off-screen; the RMB
  hold that keeps a view open lasts while the view is up (5 min cap; was cut at 30 s mid-aim).
- Views forget analysed symbols when they open (Qr Code 03 reuses Qr Code 02's locator names).
- Hidden symbols: the view's counter (MP_ANALYZEHUD_2D iTotalClue / iNumberFind traces) says one remains with no
  locator: "queda un símbolo oculto... Intro mira alrededor"; Enter sweeps a 11x7 grid until a thought shows
  ("SÍMBOLO OCULTO", which unlocks the fence crawl) and lets go.
- Objective helper: hinted objectives re-queue every time they show (PISTA ACTUALIZADA = THOUGHTS_0501M_DATA_
  DOWNLOADED names the next "qr code"), unhinted thoughts keep the hinted far places listed, retries reset.
- Walks: stop where the destination's prompt is drawn ("walk: ... drawn on the way"); end under/over a target on
  another storey (was pacing 100 s under a wall graffiti); no path -> the locator's script-zone spots after the ring
  points (Qr Code 04 street side); B also stops a search and its steer.
- Prompt matching: an action anchored on the player (graffiti EXAMINE, always 0.3 m from Markus) counts for a
  destination within 8 m if shown after it was chosen. Clue hints (SIGUIENTE GRAFITI) do not take Enter from an
  action announced just before.

**Built, not verified**: Backspace leaves a search view; RMB hold the game did not take (no progress) released after
3 s; autowalk::LookOnArrival (unused).

**Later in session 11 (verified)**: Qr Code 05 (junkyard / parking): 2 of 3 from the ground, the hidden-symbol
sweep correctly finds nothing (the third is only visible from the roof), Backspace leaves the view (verified);
"BUSCA EL MODO DE LLEGAR AL TEJADO" -> helper "Parking Push Dumpster 02" (hint REACH_ROOF=push dumpster), Enter
"MOVER, mantén E" (+ "mantén el ratón hacia abajo" composite), Enter "SUBIR ... pulsa Espacio", EXAMINAR on the roof,
last symbol -> "PISTA ACTUALIZADA" -> helper "Qr Code 08, 39 m". The checkpoint (CONTINUAR) is now at the parking
entrance (-45.4, 0.1, 31.5), past the fence.
**Preconstruction (first one, roof gap, done once)**: prompt "PRECONSTRUIR, mantén F" (scanner Actions view + Enter;
B toward Qr Code 08 has no path and steered instead). The view is a selection view with route locators
slPrec2_N01_Fail / slPrec2_N01_Succ, then N02_*; MP_TIMELINE_PRECONSTRUCT traces QDF_addChunk {chunkId, start, end,
successful, childId, lastChunk}, QDF_highlightChunk {chunkId} (route aimed at), QDF_setProgress {fProgressValue,
chunkId}. Tutorials: THOUGHTS_0801M_TUTOPREC01/02/03_PC (preview key D, rewind key A, mouse selects a route); failing
routes show THOUGHTS_0501M_PRECFAIL01..06 ("WOULD BE TOO HIGH"...). Flow done: Enter (analysis aims at a route marker:
-102 then -103, both happened to be the Succ ones), D held 4-5 s (preview plays, next node appears), after the last
node "ConfirmPath": "CALCULAR, mantén botón izquierdo del ratón" (Enter), "EJECUTAR, pulsa W" (Enter) -> Markus
climbs across. NEEDED: a route chooser (Tab between the node's routes, each announced; which one is aimed), D/A
explained in the view announcement, failure thoughts read, and silence the timeline's timer HUD ("00:489").
**Also seen**: after a CONTINUAR load at the parking, the station-hall descriptions (SEQ 0501M_sShowL2Tuto... / VID)
were spoken at load and again later: description anchors firing out of place.

**Open (session 11)**
1. Continue 05M from Qr Code 05 (walkthrough above). Preconstruction (route preview: L2/R2 on pad) is new UI.
2. The view's counter changes ("1 de 3") are not spoken (only at view open); "TUTORIAL" alone is spoken once.
3. Search for a high target (Qr Code 03) still tries spots behind the wall (~30 s) before the prompt shows.
4. Hint keys added: THOUGHTS_0501M_LOOK_FOR_GRAFFITI / DATA_DOWNLOADED = qr code (mod/scenes/hints.txt).
5. Scanner names the player-anchored EXAMINE after the nearest object ("EXAMINAR: Street Fence").
6. Only ENG and SPA lang files exist: every other game language still missing (release blocker, rule 19).

## SESSION 10 (2026-11-28) - load crash FIXED (movie affinity), verified 30/30 loads

**Load crash (AS3 GC, exe+0x10543a0): fixed by movie affinity, verified 30 clean loads in a row (20 CONTINUAR with
crashloop_vanilla.sh, 10 chapter select -> A LA FUGA checkpoint with crashloop.sh), 0 "refused" accesses logged.
Before the fix the same routes crashed 5 of 18 loads.** History of the hunt below. Session 9's gcwatch did not fix it: 2 of 2 CONTINUAR loads
crashed at the start of session 10, and after widening the guard (every root push during a collection that is not
the collector's own call is skipped) crashloop.sh still gave 4 loaded / 2 crashed. Facts:
- The movie being destroyed at the crash (activity ring: "movie destroyed" without "movie gone") was
  MENU_SURVEY_TADIDAS in 4 crashes and MENU_OPTIONS in 2 (the 05M CONTINUAR crash and crashloop run 3).
- Kill-list shapes differ between crashes: (a) node at collector+0x4c0 with flags b07ffff0 (refcount 0x3ffff0 =
  pinned 0x3fffff minus 15) reached through a node whose "vtable" is unaligned .rdata (exe+0x19fa81e); (b) the list
  head already points at freed / reused memory. Both read as use-after-free / over-release, not a single bad push.
- Advance runs on one thread (render/UI), movie destructors on the main thread; the mod's dtor hook holds its lock.
- Bisect plan (tools/playtest/crashloop_vanilla.sh N label: CONTINUAR route, works with and without the mod):
  1. vanilla (dinput8.dll moved to dinput8.dll.vanilla-test-off), 2. dev flag no_abc, 3. noop_handlers (injections
  run, mod handlers return at once), 4. skip_<callback> flags (as3bridge Injections), 5. full mod. Accept: 30+ clean
  loads in a row, CONTINUAR and chapter-select routes.
- New dev flags: noop_handlers, skip_<callback> (e.g. skip_DBHA_trace), rcwatch (refcount probes).
- Bisect results (CONTINUAR route, crashloop_vanilla.sh): vanilla 10/10 clean; mod with no_abc 10/10 clean; full
  mod 9/10 (1 crash). Earlier today full mod: 2/2 CONTINUAR crashes, chapter route 2/6.
- rcwatch measured: the thunk's conversions, the mod's AddRef/Release and string refcounts are all balanced (no
  over-release anywhere the mod counts). No value held at destruction, no calls during destructors in crashed runs.
- **Root cause (strong hypothesis, fix under test)**: thread race, not refcount arithmetic. Movies advance on the
  render thread, but the game also runs a movie's AS3 on the main thread (crash run 4: six QDF_* calls on the survey
  from thread 36228 right before its destruction). The mod's frame callbacks ran on *every* movie's Advance and
  read / released objects of *other* movies (screens::Frame checked every queued focus report with IsShown - the
  hidden survey and options menus queue ~20 at startup; prompts / choices read all their movies in one frame). So
  mod code touched a movie's AS3 heap from the render thread while the game ran that movie's AS3 on the main thread.
  The mod's own lock serializes mod vs mod, never mod vs game.
- **Fix: movie affinity** (uiframe::Current): the movie running on this thread (its Advance, its ExternalInterface
  calls, its destructor). gfx refuses (logs "refused") GetMember / Invoke / VisitMembers / AddRef on another
  movie's objects; held values are handed back with gfx::Drop (released in their own movie's next frame or by its
  destructor). screens / prompts / choices frame callbacks handle each held object only in its own movie's frame
  (choices: one option per frame, the line spoken once all are read). Menus verified to still speak (main menu,
  options with values and descriptions, keep-changes popup), 0 refusals logged.
- Options screen (MENU_OPTIONS_PC) shows through QDF_onShow / QDF_onHide, not QDF_show: it now counts as an open
  menu (Enter in its category list had started a gameplay sweep "Mirando alrededor"; verified gone) and is read as a
  shown screen ("OPCIONES", "VÍDEO" on opening, verified).
- OPEN: moving in the options category list (Down) speaks nothing - no focus event arrives and no game trace either;
  not known whether the key reached the list (menu buttons do not show in screenshots). Investigate next session.

**Story position (end of session 10 work so far)**: 05M, station hall. The first symbol (subway graffiti) is solved
blind: tools/playtest/route_05m_qr.sh replays it (CONTINUAR, COMPROBAR SÍMBOLO, B to "QRCode 01Subway", EXAMINAR,
Enter aims + clicks -> "PISTA ACTUALIZADA", "BUSCA ESTE GRAFITI"). The objective helper then says "Para el
objetivo: Qr Code 02, 45 metros, a la izquierda, abajo. B: ir." (verified).
**BLOCKED**: B walks to the top of the down escalators ((9.6,-55.7) / (7.4,-56.4)) and stops "no progress"; W with
the camera on the "Escalator Down" zone does not move Markus forward either, A/S/D do. Shift hint ("SIGUIENTE
GRAFITI", 8 s hold) only shows the next graffiti's picture in Markus' hand; it did not unblock. Next: find what
lets Markus onto the escalators. Facts found: script zones zBlockStationEscalator01 (5.4, 7.16, -55.42) and
zBlockStationEscalator02 (7.65, 7.07, -55.76) sit exactly where he stops; zExitEscalator (5.25, 0.38, -39.9) at the
bottom plays the exit sequence (extract/lua/0015b_2: GM_fPlaySequence). Walkthrough order (gamerguides, Jericho):
graffiti 1 on the wall left of the train (done) -> magazine on the bench -> "talk to the android on the left" ->
"straight ahead is the next wall of clues" -> "go down the escalator at the right end of the station, and use the
human exit" -> outside, scan the wall straight ahead (graffiti 3), android at the bus stop. So the blockers likely
lift after the android talk and/or the second station clue; the objective hint "qr code" jumped to Qr Code 02
(outside, too early). Next: find the android (no talk action was in range at the escalators) and the second wall.

**Session 10 verified in game**
- 05M symbol search (selection view assist): see story position. Shift clue hints released after 3 s (Shift stayed
  held 30 s and blocked walking). RMB hold kept while a selection view is up (1.5 s grace after the prompt ends).
- Objective hints may name places beyond 40 m / other floors (scanner g_wanted, up to 200 m); a hinted objective
  whose place is not registered yet is retried every 2 s for 10 s. hints.txt: THOUGHTS_0501M_FIND_THIS_GRAFFITI=qr
  code (only graffiti not yet decoded keep their "sl" point).

**Session 10 other work (built, not verified in game)**
- 05M symbol search (now verified, above): the view is the engine's SCREEN_SELECTION_CONTROLLER (class 0xfe4; same controller under
  GM_fAnalyse, GM_fFacialScanner, GM_fPreconstructScan, GM_fBBloodScanner, fQrCodesAnalyseV2 - every analysis
  view). game/selection.cpp hooks its scan (FUN_140b44fc0) and reads each registered locator's screen position and
  reticle distance (PATCH_TARGETS.md). analysis: Enter in such a view brings the nearest pending locator on screen
  (spiral), centres it (closed loop, measured gain), waits SelectionDelay for the prompt and performs it; an RMB
  hold prompt (EXAMINAR) stays held while the view is up; "Vista de búsqueda: N objetivos" on entry.
- core/audio.cpp: gta_sa's miniaudio cue engine ported (rule 21). First use: the selection view's beacon (target
  position relative to the reticle, faster when closer, bell within the radius). Screen-y sign is a HYPOTHESIS.
- tools/luadis.py: Lua 5.1 chunk lister (constants, opcodes) for extract/lua.

## WHERE WE ARE (session 9, 2026-11-28)

**Story position**: 05M "Jericho" (Markus), station hall after the train intro. CONTINUAR loads the 05M start (the
04K reloads of the crash hunt saved progress, but CONTINUAR still goes to 05M). Reached blind: check symbol (Enter
holds Shift), Tab to "Qr Code 01" (the graffiti, Places), B, Enter -> EXAMINAR (hold RMB) opens the symbol search
view. **Blocked there**: see Open 1.

**Session 9 changes**
- **Load crash fixed (AS3 GC, exe+0x10543a0)** - game/gcwatch.cpp. Cause, from a reproduced crash with new
  diagnostics: during a movie's final collection a release (FUN_140e695f0, the only root push outside the collector)
  pushed a node that was still linked in the collector's kill list onto root list 0 (next = null); the kill loop
  freed it and read null. The hook leaves such a node in place (its prev node points back at it, the collector is
  collecting) and logs "gcwatch: BLOCKED ..." with the releaser's stack; every other release runs unchanged.
  Pushes of unlinked nodes during collections are normal (a pinned object, vt exe+0x19f90e0, at every movie
  destruction: "gcwatch: normal ..."). Verified: before 1 crash in 5 loads of 04K from the flowchart (and ~1 in 15
  in session 8); with the guard 10 of 10 clean (the BLOCKED case did not recur in those 10, so the guard itself has
  not fired yet: if "gcwatch: BLOCKED" appears in a log, check that the load went on).
  Ruled out on the way: off-thread AS3 calls by the mod (none: gfx checks every call, "outside the game's UI
  callbacks"), ObjectInterface shared between movies (no), ExternalInterface calls inside the destructor (none seen;
  such calls now run without a handler anyway).
- Crash forensics kept: the three previous logs are kept (DetroitAccess.1.log .. .3.log); an AV in the collector
  logs its lists (root lists, kill list both ways) and adds their memory to the minidump; a ring of the mod's recent
  AS3 activity is logged (gfx::Note); movie destructions log the movie name; tools/re/sym.py (mod dll offset ->
  function:line with the archived pdb), tools/re/gclist.py (walk a GC list in a dump).
- dev flags (dbh_access/dev_flags.txt, core/devflags): `no_abc` loads the AS3 unpatched (bisecting). Dev command
  `face x y z`.
- tools/playtest/crashloop.sh (N relaunch + flowchart load, CRASH / BLOCKED count), crashloop_blind.sh (no_abc:
  fixed key counts; menu buttons are invisible in screenshots until a key is pressed), menucycle.sh (leaving a
  flowchart does NOT destroy its movie: only level loads do), rmbsweep.py / rmbshots.py (hold RMB + mouse grid /
  screenshots), capture.py: 1280x720 frames, story cinematics (chapter-prefixed SEQ) get 3 frames over 3.5 s,
  ambient loops (CARL_..., JERICHO_...) none.
- re/story_sequences.txt: every chapter's sequence names from BigFile class 0x10c0 SCRIPT names (DETROIT_<ch>_
  <place>_<seq>): the checklist for SEQ descriptions (includes interactions and ambient loops; describe the
  cinematics). Chapter codes there are the engine's (0101K, 0201C ...).
- 05M descriptions (ENG+SPA, all verified firing): VID:1920x1080_197f_b9384e4d (the "find Jericho" memory),
  SEQ:0501M_sTrainIntro/WatchHand, .../SOUND_Start_Watch (the symbol while Shift is held), SEQ:0501M_sShowL2Tuto/
  Movie_2 (station hall).
- Composite holds skip the clue hint ($GUI_ACTION_CLUE, "SIGUIENTE GRAFITI, mantén Mayúsculas"): EXAMINAR on the
  graffiti held Shift too (verified fixed).

**Open (session 9)**
1. 05M graffiti symbol search: holding RMB on "Qr Code 01" opens MP_ANALYZEHUD_2D ("0 de 1 SÍMBOLOS QUE HAY QUE
   BUSCAR") + MP_ANALYSE_RETICLE; the mouse moves both the reticle and the camera over a dark mural. When the reticle
   is on the hidden symbol the game shows "PULSA EL BOTÓN IZQUIERDO DEL RATÓN PARA ANALIZAR EL SÍMBOLO"
   (THOUGHTS_0501M_TRIANGLE_TO_ANALYZE_PC). No data found yet: targetCount 0, reticleX/Y/state constant in
   QDF_update, no new interaction points (acts) during the view; facing::Face toward slQrCode01 (33.6, 8.2, -56.0)
   ends at once (the view camera is not the gameplay camera it reads); grid sweeps (120 px x 9x7, 60 px x 15x11,
   100 px x 11x9) found nothing. Next: find the symbol test (Lua script of 0501M around "QrCode", or the camera the
   view uses), then an assist that guides the reticle by sound / Enter. The prompt's hold is released by the mod
   when its progress fills, which closes the view: the assist must keep RMB held.
2. Descriptions for the cinematics of 01C .. 04K (only subtitle-anchored ones exist before 04K): replay each chapter
   with capture.py (story SEQ bursts) and write SEQ entries; checklist re/story_sequences.txt.
3. Session 8 open items 0b-7 remain.

## Session 8 (2026-11-28)

**Story position**: 03C "Esperando a Hank" COMPLETED blind (52%: Fowler's briefing, Hank's desk talk 2/2/2, Connor's
desk, deviancy files terminal read + "scan all" held, Hank storms out). 04K "A la fuga" (Kara, motel) in progress:
woke Alice, bath, hair cut + black dye + LED removed in the bathroom mirror, bath stopped, window opened, TV remote
taken: flipping channels (S, the only prompt) reaches the news with Todd's interview, then the talk with Alice
(choices), "CONSIGUE ALGO DE DESAYUNAR PARA ALICE", the motel door ("Find Food", ABRIR) -> Connor and Hank arrive.
Now playing Connor in the motel reception ("REGISTRA LA HABITACIÓN 28 DEL MOTEL"): the room ("Hank Open Room",
26 m, upstairs) has no path; the door detour now tries "Reception Door" but the game draws no open prompt there.
Next: find how Connor leaves the reception (talk to the receptionist? "Debrief Hank"? look hint?).

**Session 8 changes (verified in game unless marked built)**
- **Cinematic descriptions without dialogue (user requirement 2026-11-28: descriptions first, never depend on
  subtitles)**: game/sequences.cpp hooks FUN_140715ce0 (sequence events, fed on every StartMovie whether Twitch is on
  or not) -> "SEQ:<chapter>_<sequence>/<clip>" keys ("SEQ:0401K_sMHankGoToRoom/mGoToRoom" fired its description,
  verified), "SEQ:<prefix>*" patterns. Every distinct sequence/clip is logged once per load ("scenes: sequence …")
  and tools/playtest/capture.py takes a screenshot at each (and now follows the log across game restarts): that is
  the authoring checklist. Ambient loops (…Cyc, Homeless, Umbrella…) start at load: do not describe them there.
- Videos: BinkOpen / BinkNextFrame / BinkClose hooked; videos come from memory (no file name) and are identified by a
  header fingerprint "<w>x<h>_<frames>f_<hash>"; "VID:<fingerprint>" fires when a video starts advancing (TV
  channels preload at level load and only advance while watched). Built; TV channel ids not yet recorded.
- 04K finished (23%: Connor reached room 28 via "Chamber", Kara spotted at the crossing, Connor's chase lost them,
  people mover). 04K descriptions: 8 SEQ entries (room 28 opened, leaving the motel, rainy street, spotted, chase,
  lost, people mover x2) + 2 earlier. 05M "Jericho" started (@05M written): graffiti trail, "SIGUIENTE GRAFITI
  (Cam Rousse Puzzle), mantén Mayúsculas" shows the next graffiti - navigation to it not solved yet.
- Load crash in the AS3 GC (exe+0x10543a0, MENU_CHAPTERS_01 destroyed) happened once in ~15 loads this session.
- CyberLife survey (MENU_SURVEY_TADIDAS, Extras > ENCUESTA; also the launch / end-credits survey): every question
  read with "N de 10" (SurveyPopup.show injection), the selected answer with its position ("NO, 2 de 3": the list
  marks it only by colour; getSelectedIndex()), results page per question: "1 de 10. <question>. TU RESPUESTA: X.
  RESPUESTAS DEL MUNDO: SÍ 52 %, NO 27 %, NO LO SÉ 21 %" (left/right), Escape back to Extras. The survey was
  answered once on the dev save (neutral answers where offered) to reach the results page.
- Counters "1/10" spoken "1 de 10" (screens Counter, scanner "N de M"); singulars "1 metro", "Detenido a 1 metro",
  "1 pista" (text::Plural with "<key>_1"), text::NofM.
- Police terminal (POLICEWORKS_INTERFACE_01, 03C deviancy files): each file read in order "ARCHIVO 2 de 6.
  SOSPECHOSO. REFERENCIA…, VÍCTIMA…, ESTADO…, ASIGNADO A…, AGENTE…, IMPLICA A UN ANDROIDE…, details, agency/dates"
  after its typewriter (W/S page); after 4 files "TODOS LOS ARCHIVOS. ESCANEAR ARCHIVOS, mantén A" (holding A scans).
- Magazines: Enter right after hearing a prompt performs that prompt ("just announced" rule, 8 s), even with an
  older walk target pending (03C LEER at Fowler's door). Arrow keys pick the prompt whose direction matches (built;
  the game already followed the drag direction).
- Enter on a place / person / object chosen with Tab (newer than the last walk target) walks there and performs or
  searches its action, no B needed (Computer Connor, Running Bath, Window verified). A choice is used once.
- Scanner keeps the chosen item across rescans (a second objective rescanned and B walked to Fowler instead of Hank).
- Facing: an axis that stops responding (camera pitch clamp, 03C: -8° short at a desk) counts as done after 6 pushes
  without progress ("pitch err -8.2 at limit"): M / search facing no longer spin for 6 s.
- Search: a prompt naming a related locator (shared word of 5+ letters, within 2.5 m) counts as the destination's
  ("Computer Connor" -> "SENTARSE (Sit At Computer)") - built, not verified.
- Choice labels drop the developer hint after "/info/" ("¿BAÑO?/info/HOW ABOUT A BATH?", 299 strings) - built.
- Dev names: "ob", "o", "z" prefixes dropped ("ob Hank Phone" -> "Hank Phone") - built. Motel 04K names carry an
  "M" prefix ("MRunning Bath", "MTV") - not handled yet.
- Objective hook (game/objectives.cpp, FUN_14091d120 SetTaskText): objectives set while the list is hidden are said
  at once ("CONSIGUE ALGO DE DESAYUNAR PARA ALICE" the moment it was set, verified); shared "heard" set (normalised
  hash) with MP_TASK_LIST. Objectives created with a new task (e.g. "REGISTRA LA HABITACIÓN 28") still come only
  through the HUD when the game shows them.
- Objective hints (dbh_access/scenes/hints.txt, "KEY=name part"): objectives whose id does not name the place
  (BREAKFAST -> "Find Food", INVESTIGATE -> "Hank Open Room", FILES -> "Computer Connor", BRIEFING -> "Fowler
  Office") - built; add a line per such objective while playing.
- Scanner: script controls "SC…" filtered (04K reception places 27 -> 10, verified); motel "M" prefix dropped
  ("Debrief Hank", verified).
- Enter on a chosen item while a magazine is open leaves it first (built); door detour may use a door on the
  player's storey when the target is on another one (Connor in the reception, verified it tries the door).
- Scene descriptions: 03K +5 (wake-up, bus shelter, stolen clothes, laundromat back room, new outfit), 03C +7 (intro,
  Hank, free desk, donuts, Fowler's office briefing, Hank slumped) ENG+SPA.
- Tools: tools/callers.py (direct callers of a VA), tools/bytescan.py (byte pattern -> function),
  tools/frida/tasks.js, tools/playtest/to_survey.sh, tools/playtest/route_03c_files.sh.

**Open (session 8)**
0. Descriptions first: replay every chapter with capture.py running and write SEQ descriptions for each story
   cinematic (01C … 03M were described only from subtitle lines; wordless cinematics there are still silent).
   Record TV channel / screen video fingerprints (VID:) with what they show.
0b. 05M: reach the next graffiti (the Shift hint only moves the camera).
1. 04K: Connor out of the motel reception to room 28, then the chase (Kara and Alice across the highway: QTEs).
2. Objectives created with a new task are not caught by the hook (only text changes of existing tasks).
3. TV channels have no subtitles (descriptions need another anchor: the remote's prompt / channel index).
4b. Stale prompts: after leaving a magazine, its PÁGINA 1 prompt stayed in the actions list as visible.
4. The 03C checkpoint varies (briefing sometimes passes by itself); "ENTRA Y ESCUCHA" has no clear target (the
   helper finds nothing for THOUGHTS_031C_BRIEFING; walking to "Fowler Office (2)" and waiting worked).
5. Searches are slow (40 s around "Computer Connor" with "Detenido a 2 metros" stops) - see the related-name match.
6. "0%" spoken while loading (loading bar).
7. Session 7 open items 1, 3, 4(partly done), 5, 7, 8 remain.

## Session 7 (2026-11-28)

**Story position**: 03K "Fugitives" COMPLETED blind (31%: cashier talk, Alice as diversion, cash register, motel
room 28, Alice's clothes on the radiator, promise, lights off, bed). 03M "From the Dead" COMPLETED blind (68%:
diagnosis, crawl, both legs, eye / audio processor / pump regulator swaps, climb out). 03C "Waiting for Hank"
(Connor, police station) in progress: Amanda, reception, Hank's desk found (look at the officer at the next desk
with Q -> "ESPERA AL TTE. ANDERSON"), sat at the desk ("EXPLORA LA COMISARÍA"). Hank has not arrived after ~10 min:
the trigger is probably exploring (THOUGHTS_0301C_*: files on divergence, the deviant in the cell, Fowler's
meeting, Hank's desk items). Checkpoint reloads the lobby (reception must be redone: B "Android Reception 01", 1,
Enter).

**Session 7 changes (verified in game unless marked built)**
- Choices: labels come from the option's own loc key (QDF_setText sText -> loc::Translate), locked options say
  "bloqueada" (iLockStyle). 03K shelter choice had read "[. 3: [ VE AL MOTEL ]" (verified on 03C choices).
- Walk resume after a one-option offer only when the destination is >= 6 m away ("offer near 'Amanda'; not
  resuming", verified; 03K cashier "1: HABLAR" had been walked past again and again).
- Prompt/focus name match ignores copy numbers ("Take Eye (2)" vs "(Take Eye 01)", "Motel Room Door Ext (2)"):
  B + Enter on "Take Eye (2)" performed EXAMINAR at once (verified).
- Label chaining: a bare prompt within 10 s of a labelled win continues that action ("INSERTAR, pulsa S",
  "SUBIR, mantén Q", "COGER, pulsa S", verified). A step after a win is re-announced even if its line repeats.
- Analysis assist (Markus' diagnosis): off-screen targets get big camera steps; a target is marked done only when
  centred (all 4 parts with Enter, verified). Marker mode (Kara's quick-thinking) is off for live analysis views
  and for a destroyed reticle movie (Enter during the 03M crawl had started marker sweeps; verified fixed).
- Screens: button hints (ATRÁS / SELECCIONAR + key glyph) dropped from show texts; a screen + its popup say the
  message once (survey popup, verified). Flowchart node labels join their line breaks with spaces (built).
- Relationship notices: direction from GLOBAL_GAUGE_BENDING iState (AS3 BendingState: 0 up, 1 down, 2 unlocked,
  3 locked, 4/5 up/down a level): "AMANDA. baja" (built; "AMANDA" alone was read before).
- Built, not verified: Enter with a choice on screen and no prompt repeats the choices instead of searching; a
  prompt that appears after a B walk with its engine action within 3 m of the destination is performed by Enter
  (03C "CONECTAR" was ignored for a search); objective helper accepts a place whose name contains the objective
  word itself (RECEPTION -> "Android Reception 01").
- Verified later: Enter with a choice on screen repeats it ("enter: choices shown"); Enter performs the scene's
  next prompt at the walk's destination ("CONECTAR" at reception). Enter at a destination whose only drawn prompt
  is a look hint holds Q (built after the nameplate; first try ended too early: look hints now stop when their
  timer reaches 1, not when the progress fills - built).
- tools/playtest/to_game.sh answers the launch survey popup with NO.
- Chapter-end flowchart readout verified (03K "30 desbloqueados", 03M "14 desbloqueados").

**Open (session 7)**
1. 03M junkyard: the navmesh go-to fails beyond the current section until the story unlocks it; the scanner lists
   many corpses ("Body Only (4)", "Head Cut") - noise for a blind player. "Grid Obj 000" appears as a prompt target.
2. Long silent waits: objectives that change while the list is hidden are not announced (03K "CONSUELA A ALICE",
   03K "APAGA LA LUZ" only after the 4-min tutorial reminder).
3. Kara stuck in the motel bathroom ("no progress"); a dev walk out of it worked.
4. Plurals: "1 metros", "1 pistas".
5. Unverified from session 6: marker finder, pause-menu title (should now drop hints).
6. facing::Face never converges in the 03C police station ("facing: gave up after 60 steps", logged now): M and the
   search's "facing it first" do nothing there. Measure the camera yaw response in that level.
7. Look hints show only within a range / facing and hide again within seconds (03C cell door); the search and the
   sweep miss them. Remember a look hint's anchor (gesture screenPos) like g_seen does for actions.
8. Objective helper: "FINDHANK" skips "Nameplate Hank" because several names share "hank" (sharing heuristic).

 6 (2026-11-28)

**Story position**: 02K finished with the good ending (Kara and Alice took the bus, 38%), 02M "Broken" finished
(AGUANTAR, Carl's heart attack, police; 68%). 03K "Fugitives" in progress: CONTINUAR reloads its first checkpoint
(the bus stop). Reached so far: laundromat (clothes stolen, tools/playtest/route_03k_laundry.sh), the abandoned
house ("the fence can be cut with a wire cutter"), inside the supermarket at the pliers ("Pliers Super Market":
looking at them with Q shows "tool for the fence?", no take prompt appeared yet - next: find how to take them;
the cashier may have to look away).

**Session 6 changes (verified in game unless marked built)**
- Fight mash prompts ($GUI_ACTION_MASH) spoken on their first frame as "pulsa D repetidamente" (no generic label,
  no "Fake Object" name); timed / marker-view prompts carry no object names ("Downstairs Window 01" is noise).
- Load crash fix: gfx keeps a registry of held (AddRef'd) values; the movie destructor hook releases the mod's
  values of that movie first (gfx::ReleaseForMovie), Release never clears a still-linked node (the old timeout path
  zeroed nodes in the movie's list -> null data in the AS3 GC). About 5 loads since, 0 crashes (1 crash before the fix).
- trail.cpp: breadcrumbs of where the player walked; when the navmesh go-to fails (Kara leading Alice: every path
  to the ground floor fails), autowalk follows the walked trail ("Sin ruta; sigo el camino ya recorrido") - B to
  "Main Door" took Kara and Alice down the stairs (verified 3x).
- Steering is key-based now: W/A/S/D chosen relative to the camera direction learned from the player's motion
  (02K's escape has a fixed camera the mouse cannot turn). It lets go of the keys the moment a timed prompt is
  initialised (a held S had chosen "run to the garden" for the player) and when choices appear.
- Objective helper: objectives.txt (hashes of every THOUGHTS_* text in all languages -> key; tools/scenes.py
  anchors). A new objective of the current chapter makes the scanner select the nearby thing its id names and say
  "Para el objetivo: Bus, 24 metros, delante. B: ir." (TAKEBUS -> Bus: the bus was caught; SERVEWHISKY -> Whisky
  Bottle; MAKELEOLEAVE -> Leo; GOTOALICE -> Alice). Rules: the word ends the id, or the thing's whole name is that
  word; verbs never match; another chapter's id with the same text is ignored; lists of objectives are not goals.
- Objective list (MP_TASK_LIST): only new lines are read, the full list while the right button is held.
- Scene descriptions: "KEY|AFTER=text" variants (used when AFTER's text appeared earlier since the load); scoped
  objectives may be short ("ESCAPA"). 02K escape/bus/ending descriptions, 02M chapter descriptions (ENG+SPA).
- Arrow keys answered direction prompts in 02K and 02M's wall sequence (wins).
- Built, not yet verified (no chapter end since): chapter-end flowchart reads the newly lit nodes ("N desbloqueados: …", hook on
  FlowchartManager._updateNodeStateDuringAnim, labels via getLabel() + loc). First try read empty labels (text
  fields hidden) -> now uses getLabel keys. Marker finder (corner-referenced sweep) not reached again (fights went
  straight to the escape).
- Tools: qte.py sends keys in-process (mash ~12/s in a thread, one choice of two labelled prompts),
  route_02k_escape.sh, sheet.py (contact sheets for authoring), log line "build yyyymmdd-hhmmss".

- Later in session 6 (03K):
  - Door detour: when no door lies on the way, the nearest door around is tried (exits may lie away from the
    target), furniture/machine doors excluded, "MARCHARSE"/"SALIR" prompts count as doors: B to the crashed car from
    inside the laundromat -> "primero abro ... (Lavomatic Door Inside)" -> MARCHARSE performed -> walk resumed
    (verified). Steering reads the live camera when the mouse turns it, learns it only for fixed cameras; reached the
    car outside by steering (verified).
  - A one-option untimed choice ("1: HABLAR" passing Alice) no longer cancels the walk: autowalk::ResumeRecent
    (verified). Timed / multi-option choices still stop walks.
  - HUD: titles animating letter by letter ("SAL DEL AUTOBÚS. A. L. D. E…") drop the one-letter pieces (built).
    Subtitles: a line shown in the last 5 s is not repeated (alternating duplicates "A, B, A, B", built).
  - Scanner: script switches ("Activate…Part", "Traffic Launcher", "UTurn…", "Restart…", "Incomming…") are noise
    for entities and zones (verified: bus stop list 25 -> 18 items). Objective helper skips words that many nearby
    names share ("Lavo…" = the place, not a target).
  - Composite holds in the laundromat (hold E -> rotate; hold Space -> hold E -> mouse up) performed with Enter
    (verified). Look hints ("mantén Q para mirar") are the player's Q: the washing machine and the pliers only
    offer their action after Kara looks at them.
  - 03K descriptions (chapter, bus, street, laundromat, the man's clothes) ENG+SPA.

**Open (session 6)**
1. "Detenido a N metros" when the engine takes over a walk for an interaction (02M whisky trolley) is misleading.
2. The B walk off the 03K bus went up the aisle and was put back by the game; W walked off.
3. Unlabelled hold prompts ("mantén E", "mantén Espacio") still say nothing about what they do.
4. 03K exploration is long for a blind player: objectives name places by dev names (Lavomatic Door Ext, Squat Fence
   From Street); the pliers puzzle is unsolved (see story position).
5. Pause menu title reads the button hints ("PAUSA. ATRÁS. SELECCIONAR").

## Session 5 (2026-11-27/28)

**Story position**: 02K "Stormy Night" played several times from its checkpoints; every run ended in the time-out
branch ("KARA TARDA DEMASIADO -> TODD MATA A ALICE", flowchart 11%) because the mod's navigation was too slow for
the scene's scripted time limit (see open issues). Chapter select -> 02K -> "TODD SE ENFADA" reloads the wall section
(tools/playtest/load_checkpoint.sh "NOCHE DE TORMENTA" "TODD SE ENFADA"). The save now holds 02K at 11%.

**Session 5 changes**
- Verified in game:
  - Scene descriptions: prefix patterns ("X5002X_MAINMENU_*" = every Chloe line -> main menu description fired);
    chapter-scoped entries ("[02K]" section in mod/scenes/*.txt: objectives shared with other chapters, e.g.
    "NO TE MUEVAS", become anchors while that chapter is loaded) - THOUGHTS_0201K_DONTMOVE / GOTOALICE / REASONTODD,
    X0201K_DINNER_GOWILD_*, X0201K_TIMEOUT_ALICEDEAD_* all fired at the right moments. 02K descriptions authored
    from shots/capture/02K (ENG + SPA). tools/scenes.py: "PREFIX*" keys, "[CHAPTER]" scopes, anchors.txt has an
    optional third column (scope).
  - Programming wall (02K): hold Q, then the composite "mash left button" is performed automatically (verified twice).
    Glitched HUD copies ("NO TE MZEVAS. NO T& MUEVAS") are dropped (screens.cpp NearSame: <= 2 edits from a line in
    the same read, the previous snapshot or any HUD line of the last 20 s).
  - Enter prefers a scripted prompt that appeared after a B walk (no engine action behind it) over searching the
    old walk target ("perform: scripted prompt 'mantén Q' after the walk", verified).
  - Flowchart checkpoints are read: injection CheckpointComponent.select -> DBHA_focus ("LA CENA ESTÁ LISTA,
    CARGAR PUNTO DE CONTROL"); Enter loads, the save popup is read. Arrows pan a cursor; Enter only works while a
    checkpoint is selected.
  - Tutorials drawn with a mouse on keyboard (iPadButton 3/8/11/19) no longer add a wrong "Key: Space".
  - Choices stop any mod walk/search ("choices: stopping the walk / search", then "1: CALMADA. 2: DECIDIDA.
    3: COMPRENSIVA" read and picked; before, the search walked Kara out of range and the game withdrew them in 0.8 s).
  - Door detour candidates include scene objects named "...Door..." and prefer the door nearest the destination:
    B to Alice -> "Sin camino; primero abro ABRIR (Alice Room Door)" (before: Todd's door, next to the player).
  - 02K timing measured: after Todd starts beating Alice upstairs (~"Vamos, ven aquí" line) the time-out ending
    plays about 140 s later at this checkpoint; my test runs lost it to tool latency, a player must head up at once.
- Built, not verified in game:
  - Fight / QTE prompts (type 1) are announced on their first frame from the key binding (before: ~0.45 s late, at
    timer 0.48 of a ~1.1 s window - every fight QTE failed by ear).
  - Kara's quick-thinking view (MP_ANALYSE_RETICLE without target data + GLOBAL_MARKER_01 markers; a planned move,
    e.g. "PROTEGER, D", shows only while the reticle is on its marker): "marker_view" announcement; Enter (nothing
    drawn) / Tab sweep the camera once, remember each move's mouse offset, then Tab cycles them; Enter picks.
    (Manually verified that centring the reticle on a marker reveals the move and its key.)
  - Menu close grace: gameplay keys stay off 0.7 s after the last menu closes (Enter on the pause menu's OPCIONES
    started a look-around sweep). The sweep stops / stays silent when a menu opens.
  - Chapter intro (@code) is not fired while the flowchart menu is open (it fired while browsing chapter select).
  - gfx::Bury: forgotten Values are kept alive 60 s (movie-destructor race hypothesis) - did NOT stop the GC crash.
- Engine facts (2026-11-27): GAME_CONFIG inst +0x7a8/+0x7ac/+0x7b0 = per-difficulty factors written by
  SetDifficulty*TimerFactor_0..2 (live 1.0 / 0.8 / 0.8; handler 0x1407a6990 writes +0x7a8); semantics not yet
  measured. SetTimescaleActionDifficultyFactor writes the game manager +0x4c4 (FUN_1407cb090). Options hold
  bEasyMPress (easy button mashing). Possible QTE assists - decide with the user.
- The game was rendering 2560x1600 on a 1920x1080 display: set to 1920x1080 (options) and WindowInfo.JSON
  DISPLAY_MODE 1 (borderless; backup in saves/backup_20261127). Screenshots are still a 2x zoomed crop - cause
  unknown (not DPI, not magnifier).

**Session 5b (2026-11-28, after the user's QTE decision)**
- User decision: **never auto-perform QTEs**; check whether difficulty gives enough time; prompts must say what to
  do ("press down").
- Measured: GAME_CONFIG +0x7a8/+0x7ac/+0x7b0 (difficulty timer factors) set to 3.0 do NOT lengthen fight prompts
  (still ~1.1-1.4 s, timer +0.11 per update as before). The game is on Casual (iDifficultySet=0). Next lever:
  SetTimescaleActionDifficultyFactor (slow motion during actions; game-manager object +0x4c4, clamp 0.001..10) -
  its target object is not found yet (tools/gcfactor.py is the experiment tool).
- Verified: unlabelled fight prompts are spoken at timer 0.0 ("pulsa D"); answering 0.5 s after the speech won the
  whole fight (18 wins) and 02K went on to the escape ("HUIR") for the first time.
- Prompts are instructions now: "pulsa D", "mueve hacia abajo", "mantén el ratón hacia arriba", "pulsa S
  repetidamente" (verified spoken). Arrow keys perform a mouse-direction prompt in the pressed direction (two arrows
  = diagonal; a wrong arrow is a wrong move) - built, the arrow path logged once (Todd's door), not yet verified as a
  win. Enter still performs any prompt.
- Labelled fight prompts (two at once: open the front door "D" / run to the garden "S") are read quickly with their
  label (first read 120 ms) - built after seeing them spoken without labels.
- Mouse prompts of keyboard type below 2000 (QDKeyCode 4/5/6 = left/right/middle button): middle button supported
  (was "entrada desconocida") - built.
- Kara's marker view: on a marker the game hides the reticle and markers and shows the move's prompt; leaving it
  re-inits them. The finder now treats hides/inits as part of the view and waits on a marker for its prompt - built,
  not verified (the previous version aborted on the first hit).
- Navigation fixes verified in 02K: walks to another storey retry 3x ("target on another storey; retry 1" then
  arrived); door detour picks the door named after the destination on its storey ("Alice Room Door") and performs
  "ENTRAR" as well as "ABRIR" (her door opened by itself). People keep their height for approach points (Alice's
  lowered point had led Kara downstairs).
- Load crash: the movie destructor now holds the mod lock for its whole run; main-thread mod code try-locks
  (skips) meanwhile. 5 loads from the chapter menu since, 0 crashes (before: 3 of ~9). Keep watching.
- tools/playtest: load_checkpoint.sh (menu -> chapter -> checkpoint), route_02k_fight.sh (wall -> corridor -> Alice's
  door), qte.py --keys (answers like a player: named key / arrows). 02K description added: THOUGHTS_0201K_RUN.

**Open issues (next session first)**
1. **Time-limited scenes** (02K after the wall: about 60-90 s to reach Alice's room): B walks + 4-side searches
   (~5 s per attempt), path errors and door detours are too slow. Make searches faster, announce urgency, and make
   "B to Alice" reliably go through her door. Re-test the fast QTE announcements and the marker finder: reach the
   fight (run 1 path: wall -> B "Todd In Corridor" -> "DNCorridor Door Alice" Enter -> fight -> marker view).
2. (Probably fixed, see 5b) **Load-time crash** in the AS3 GC (exe+0x10543a0, null list head at [obj+0x68]) while menu movies are destroyed
   (MENU_CHAPTERS_01 / MENU_GALLERY_LIST); 3 of ~9 loads from the menu this session. Not the freed-Value race (the
   graveyard did not help). Next: test without the onPadUp/onPadDown/select injections in those movies, or hold
   uiframe::Lock() through the destructor (deadlock risk, watchdog logs stalls).
3. Unlabelled hold prompts ("mantén Q") say nothing about what they do; one took Kara back downstairs (02K).
4. Flowchart: only checkpoints are read; outcome nodes, locks and percentages need a list view (M3).
5. Silent game exit at 6.6 s during one startup (no crash log); the next launch was fine.
6. Popups announced twice (MENU_SURVEY_TADIDAS + SurveyPopup); pause menu title reads the button hints.

## Session 4 (2026-11-27)

**Story position**: 01MB "The Painter" COMPLETED blind (flowchart "EL PINTOR. 43%"); 02C "Partners" COMPLETED blind
at 34% (bar, face scan, Hank talk, crime scene: knife analysed + sampled, inscriptions; the chapter ended before the
attic). Checkpoint now: 02K "Stormy Night" (Kara) start, objective "SIRVE LA COMIDA" (loads fine, 2026-11-27).

**Session 4 changes (all verified in game unless noted)**
- 01MB walkthrough facts: the package goes on the entrance table ("DEJAR (Before Package Entrance)"), not the
  studio; the entrance hall is cut off from the house until then (closed door: every go-to failed with err 1).
  Route script: tools/playtest/route_01mb_carl.sh (wake Carl -> curtains -> injection -> carry, all verified).
  Carl -> dining table = push the wheelchair into zone zPreparePlaceCarl; studio = zone zStudioPlaceCarl.
- **Approach points (autowalk)**: a target off the walkable floor (Carl in bed, syringe on a bed table, a tray
  spot) makes the engine fail with a path error; autowalk now retries toward the floor below it (y - 1.3), then 16
  points around it (1.0 / 1.8 m), 350 ms each, before trying doors. Arrival for such walks within 3 m (the engine
  otherwise paces beside the bed for 30 s). Verified: Carl upstairs, syringe.
- **Door detour for every walk** (autowalk path-error handler -> prompts::OnPathError): B walks and searches both
  open a door on the way, then resume (walk resumes as a walk, search as a search); up to 3 doors per destination,
  none tried twice. Built; not yet exercised by a real closed door this session.
- **Composite holds**: keys / mouse buttons held by gestures are reference-counted (gesture.cpp Press/Release); one
  gesture ending no longer releases another's hold. Enter on a hold prompt also holds every other visible hold
  prompt (Markus carrying Carl: "mantén Q" + "mantén ratón hacia arriba"). Verified, both phases won.
- Search performs as soon as its prompt is drawn while walking (label must be read first); quiet cancel.
- **Script zones** (world::Zones, re/NAV_RE.md section 7): entity+0x958 list of shapes; shape node position read.
  Zones = the scripts' trigger volumes; Places view lists them (filtered: sound/block/camera/react/dialog/...).
  Script locators ("sl...") were tried as places and dropped (mostly markers in Connor's bar).
- Scene anchors: tools/scenes.py keeps only text segments unique to their loc key (Kara's "Claro." fired the
  Alice-book description in 01MB). 141 anchors.
- Dev: dev_cmd "walk x y z"; tools/playtest/go.sh (select + B + Enter), wait.sh (wait for a log pattern),
  zoneprobe.py (zone geometry, read-only).
- **02C "Partners" (Connor)**: bar done blind: face scan of Hank worked (profile "TTE. ANDERSON, HANK… COINCIDE"
  read by the HUD watcher), conversation choices, car exit, cordon (steering), house; investigation started
  (knife: EXAMINAR -> MUESTRA close-up done). Next: the other clues (coke, Carlos' blood, door blood, chair,
  magazines, closet, ladder trace, bat, shower curtain, missing knife) and the reconstruction.
- **Face scan / analysis assist** (analysis.cpp): the game's own controls are "hold the right button to scan, hold
  left click to analyse" (THOUGHTS_0201C_TUTOFACESCAN / _ANALYZEHOLD_PC). While the player holds the right button the
  mod announces the targets; Enter (or Enter on an "ESCANEAR" prompt, which also holds the right button) picks the
  scanner-selected person (targets named by matching camera distances to the engine's ScanTarget<Name> points),
  else the nearest to the reticle; turns the camera at the 3D scan point (facing.cpp), fine-tunes on the reticle,
  holds left click until the result. targetState: 1 on screen, -1 off screen, 0 under the reticle / face hidden.
  The game rejects faces seen from behind (THOUGHTS_0201C_NOFACE02, read): the player must stand beside the person.
- Tutorials name pad-button keys (iPadButton 1..8 -> the player's binding, "Tecla: X") - built, not verified.
- Enter on a person/object walked to that offers no prompt performs the drawn prompt instead of searching.
- Places: interaction points (clues) are listed before trigger zones; zones name rooms in Ortiz's house ("Living",
  "Corridor").
- **Load-time crash** (exe+0x10543a0, AV in Scaleform's AS3 garbage collector FUN_141053f00) reproduced twice in a
  row loading 02C with the mod, not without it (1 try). Mitigation built: uiframe::Lock() (recursive) held by all
  Advance callbacks, AS3 handlers and gfx AddRef/Release, and by the movie-destructor hook while it bumps the
  generation. Not reproduced in 4 loads since. crash.cpp now logs + dumps a first-chance AV inside that GC function
  (DetroitAccess_crash.dmp) - if it happens again, read the dump's stacks.
- Crime scene facts (02C): the right button is the mind palace there (objectives + yellow clue markers); clue
  close-ups offer sub-actions (MUESTRA drag down, ANALIZAR = hold Q with Hokami gameplay but a real action: its
  progress fills in 0.2 s and it must be held until it wins - fixed, prompts::IsLookHint). Results are read
  ("SANGRE SECA. Análisis de ADN: ORTIZ, Carlos…", "NO HAY HUELLAS DACTILARES…"). Several clues (coke, Carlos'
  blood) offered no prompt when approached: order-dependent or need the mind palace view (open).
- Enter stops a running look-around sweep before performing (the sweep's camera turn spoiled a drag).
- tools/playtest/clue.sh: walk to a clue and press Enter on each new prompt.
- Still open: the walk to Carl stays "active" through the wake-up scene (scene moves Markus); "Detenido a N metros"
  spoken during scenes; painting choice prompts ("PINTAR ESTATUA, A" / "PINTAR MESA, D") are separate prompts
  (Actions view + Tab to choose; autoplay took the latest).

## Session 3 (2026-11-27)

**MUST (user, 2026-11-27): scene descriptions for scenes, cinematics, cutscenes, rooms - see ROADMAP M4b.** Also:
build resilient generic systems rather than per-case patches; test scripts must focus the game before sending keys.

**Story position**: ch3 "A New Home" (01KB), upstairs. Checkpoint on disk: bathroom done; Todd's room: bed + bed table
done in the last run, window/guitar/furniture pending; then pills, toilets, Alice's room, Alice talk, box.

**Session 3 changes (all built; verified in game unless noted)**
- Key grammar in use (PageUp/PageDown views Acciones/Lugares/Personajes/Objetos, Tab/Shift+Tab, Enter, B, M,
  Ctrl+arrows, F1) - verified. First PageDown now goes to Lugares (view starts at Acciones).
- **Pad-button prompts name and press the player's real binding**: QDF_GetVariable(2, "iKeyBinding_<button>") on the
  prompt's `this` (QDKeyCode: 2001+ = DIK scan code, 4/5 = LMB/RMB); special keys are textures without text (e.g.
  L2 = Shift "VENTILAR, mantén Mayúsculas" verified). Key names in lang files (key_*).
- **game/loc.cpp: the game's own translations at runtime** via any movie's public QDF_Translate("KEY") (form
  without '$', verified: GUI_MENU_CHAPTERS_01KB -> "UN NUEVO HOGAR", GUI_ACTION_VENTILATE -> "Ventilar"). Async:
  held movie `this` + generation, resolved in that movie's Advance callback. Used for action labels.
- **features/scenes.cpp + tools/scenes.py + mod/scenes/**: scene descriptions (see ROADMAP M4b). Chapter detection
  from MAIN_MENU_FLOWCHART.QDF_initAllStates (latest prefix with reached states) + GLOBAL_LOADING_BARPMU.QDF_hide;
  "@01KB" intro verified. Descriptions buffer (Ctrl+Left/Right). Subtitle anchors built, not yet seen firing.
- **Focus search** (prompts::Tick): Enter on a place whose prompt is not drawn walks to it, then around it (4 sides,
  1.1 m, facing it each time) until the prompt draws, then performs it. Verified: Todd's bed (found on side 2), bed
  table. Gives up with "No aparece ninguna acción aquí".
- Prompt announcements de-duplicated (same line within 15 s; fight prompts always) - built, not verified.
- Hold/mash gestures end on win/lose or when no slot shows the action for > 1 s (prompt slots flicker) - built,
  not verified (Shift-hold ventilate was cut short by the flicker before).
- Scanner: storey prefixes "RDC"/"1F" stripped; Hokami spots read "Para mirar: X"; dev command channel
  (dbh_access/dev_cmd.txt: "select <name>", "dump", "tr <KEY>") used by tools/playtest/select_item.sh / dev.sh.
- tools/playtest/keys.py: forces + verifies game focus before every key (AttachThreadInput), refuses otherwise.
  The game only advances while in front. capture.py grabs scene screenshots + index for description authoring.
- **Acciones view** = drawn prompts + prompts seen in the last 3 min that are off screen now (g_seen: label, target,
  engine position; "RECOGER (Guitare), 2 metros, detrás a la izquierda"). Choosing an off-screen one makes it the
  focus; Enter searches (turn first if <= 4 m, then walk, then 4 sides) and performs it. Verified (guitar, bed table).
- **Look-around sweep**: Enter in Acciones with nothing chosen/drawn, or after a failed search, turns the camera
  through 8 headings and lists what was drawn. Mechanically verified; prompts only draw within ~1-2 m, so it helps
  mostly next to things.
- **Composite actions**: a prompt that appears while a hold gesture runs is performed too (ventilate = hold Shift,
  then hold mouse up). Verified.
- **DirectInput filter (core/difilter.cpp)**: the game reads the keyboard with IDirectInputDevice8::GetDeviceState
  (verified); the mod hides its reserved keys (Tab, PgUp, PgDn, B, M, F1) from the game (the game uses Tab to leave a
  magazine). Gestures that must press one lift the filter around the press; the mod ignores its own injected key.
  Verified: SALIR (Tab) left the magazine. Built, not verified: self-injection ignore.
- screens::MenuOpen() (MENU_* shown and not hidden) gates the sweep.
- Crash hunting: three silent game exits right after "show: GLOBAL_LOADING_BARPMU '0%'" (no WER event, no dump).
  The mod now hooks SetUnhandledExceptionFilter to keep its filter first (the game never called it in 3 runs).
  loc.cpp no longer holds movie Values except the persistent subtitles movie. Not reproduced since (5+ loads).
- Magazines: reading works (articles' text read by the HUD watcher; PÁGINA / SIGUIENTE / SALIR prompts).
- Checkpoints: "Continuar" restores the last section start (01KB: "bathroom done"), so every relaunch replays
  Todd's room. tools/playtest/route_01kb_todd.sh replays it (all 6 chores verified in one run, 2026-11-27).
  Remaining in 01KB: "LIMPIA EL DESORDEN" still open after bed/window/guitar/furniture/bed table/pills (zones say the
  set is TV, guitar, furniture01, pills, prospectus, window: prospectus not found yet), Alice's room, toilet
  (behind a door: no navmesh path), talk to Alice.
- Flowchart states (MAIN_MENU_FLOWCHART.QDF_initAllStates at load) are the authoritative chapter progress.
- **Door detour** (search): on a navmesh path failure, the nearest door on the way (seen "ABRIR" prompt, or a
  point of interest named "...Door...") is opened first, then the original target is searched again. Verified:
  "Corridor Door Alice" opened, then Alice's bed made.
- **Leaving views**: B and the search first perform a drawn GUI_ACTION_EXITGUI prompt (magazine "SALIR, Tab").
- Focus rules: a place's action is only one on the spot (0.6 m; a neighbour's magazine was taken for the
  furniture); a prompt naming another place never stands in for a place; objects/people accept a prompt within
  1.2 m (their prompt often names the locator: object "Todd Room Guitar", prompt "(Guitare)").
- The mod ignored its own injected keys badly: the straight-line steer holds W and the mod's "W cancels autowalk"
  fired on key-repeat, cancelling searches. Now: edges only, and not while the mod steers.
- **Chapter 01KB "A New Home" COMPLETED blind (2026-11-27)**: Todd's room (incl. the last clutter item, an unnamed
  "COGER (Grid Obj 000)" paper found only by the look-around sweep from the window), Alice's room (door detour,
  bed, window, fallen book, shelves via steering), talk to Alice (choices read, relationship notices read),
  ask Todd -> end flowchart read ("UN NUEVO HOGAR. 50%. FINALIZADO…"). Enter on the flowchart continued.
- Chapter 01MB "The Painter" (Markus) started: detected without a loading bar (new chapter id from the flowchart
  states, announced 6 s later). Objective "DEPOSITA EL PAQUETE": Markus carries the package, the engine go-to has
  no path while carrying, and the straight-line steer (now with 60/100/140-degree detours) did not move him at all
  once the camera was jammed against a wall. OPEN: walking while carrying (RE the go-to failure, or reset the camera
  behind the character before steering).
- Menus own the keys: while a MENU_* screen is open (screens::MenuOpen) the DI filter lets Tab/PgUp/PgDn/B/M/F1
  through (end-of-chapter flowchart: Tab = ESTADÍSTICAS) and the mod's scanner keys stand down (F1 still helps).
  The open-menu set is cleared at chapter starts / level loads. Built, not yet verified in a menu.
- Crash diagnostics: hooks on ExitProcess / TerminateProcess / RtlExitUserProcess log a backtrace ("EXIT:"); the
  VEH logs fatal first-chance codes (heap corruption, stack overrun, stack overflow) + DetroitAccess_fatal.dmp.
  The silent load-time exit (right after "show: GLOBAL_LOADING_BARPMU '0%'") happened again once since; the game
  does call SetUnhandledExceptionFilter (logged at 0.33 s, chained). Not reproduced with the exit hooks yet.
- **01KB progress (2026-11-27, one run)**: tools/playtest/route_01kb_todd.sh completes Todd's room (window,
  guitar, furniture, bed, bed table, pills + close-up) blind in one pass; Alice's room: bed, window, fallen book
  done. Left: Alice shelves/box, toilet ("Corridor Toilets", door), talk to Alice, chapter end.
- Labels of engine actions exist only near the spot (activation attached in range), so places cannot say "usable
  now" from afar.

## Current state (session 2, 2026-11-25)

- Game build: Steam, exe sha256 `ecf52321921387e683904e089082d76b973326fc093af14e524056715519c1cf`. Game runs in
  **Spanish** on this machine (SPA). NVDA is the speech backend.
- **Mod installed in the game folder**: `dinput8.dll` (proxy + whole mod) and `dbh_access\` (prism.dll, lang\, log
  `DetroitAccess.log`, `DetroitAccess_events.txt`). Remove both to uninstall. Deploy + relaunch:
  `tools/playtest/restart.ps1` (prints log tail).
- Verified in game (session 2):
  - Scaleform Value API works (game/gfx.cpp: GetMember / Invoke / AddRef / Release, display-list walk).
  - UI-thread frame hook on MovieImpl::Advance (game/uiframe.cpp).
  - features/screens.cpp speaks: focused menu component as "label, value" (structural read: label = TextField at
    depth 2, value = deeper texts at alpha ≥ 0.9; decorations/neighbours filtered); value changes (choice list,
    checkbox, slider via onPadUp/onPadDown) as the new value; screen open (QDF_show) texts; popups (QDPopup.show);
    and after each focus/value change any **new** non-component screen text (descriptions), diffed per movie.
  - Privacy screen: "BY PLAYING THIS GAME…" (read in English at show time on first launch — the text is localized
    later; HYPOTHESIS first-boot only), buttons "VER POLÍTICA DE PRIVACIDAD" / "ACEPTAR Y CONTINUAR".
  - First boot: voice language, text language, subtitles, subtitle size, brightness slider (+ hint), difficulty with
    its description on change. Enter = continue (KEY_UP). After first boot the game goes **straight into the
    prologue** (scene card "FECHA. 15 DE AGOSTO, 2038" spoken via QDF_show of GLOBAL_SCENE_LOCATION).
- Keys from tools/playtest/keys.py register only intermittently in menus (game's QDPadDirections repeat guard);
  send one key, wait ≥1.5 s.
- Screenshots: the game currently displays a 2× zoomed top-left quarter of its UI (also without the mod, also via
  DXGI capture) since the Options folder was reset. Not a mod issue; the log is the reliable "ears".
- Verified in game later in session 2 (2026-11-25):
  - Main menu (CONTINUAR / NUEVA HISTORIA / OPCIONES / EXTRAS / VOLVER AL ESCRITORIO; CAPÍTULOS is disabled until
    the prologue is done), quit and new-story popups, pause menu (focused item found when the screen shows),
    options: every category and every VÍDEO setting with value + description.
  - HUD watcher (screens.cpp): any QDF_* call on a non-menu movie re-reads its text (stable-text filter against
    typing animations, second look at 1.8 s): tutorials ("TUTORIAL. MUÉVETE CON LAS SIGUIENTES TECLAS"), mind-palace
    objectives ("ENCUENTRA AL CAPITÁN ALLEN", "HABLA CON EL CAPITÁN ALLEN"), scene cards.
  - Interaction prompts (prompts.cpp, GLOBAL_ACTION_01): label + input ("ARRODILLARSE, ratón hacia abajo"), F5 lists
    visible prompts with distance and screen side.
  - **Scanner + autowalk** (scanner.cpp, autowalk.cpp, game/world.cpp; offsets re/NAV_RE.md): F6 nearest entities
    with distance and direction relative to the character, F7 / Shift+F7 select, F8 walk there / cancel; W/A/S/D
    cancel. The engine's navmesh go-to (FUN_140c616e0) walks Connor around obstacles; verified 14 m walk.
    The game's main logic runs on the Scaleform Advance thread, so uiframe is the right place to call it.
  - Known gaps: entity names are developer names (English, "Dead Cop 01"); many noise entities; characters of a
    later scene section (Captain Allen, SWAT) are not in the CHARACTER table (only as SOUND_COMPONENT / SCRIPT_ZONE /
    SEQUENCE records); prompt key names for keyboard buttons; tutorial key glyphs; subtitles not spoken.
- Verified in game, end of session 2 (2026-11-25), Hostage chapter:
  - **Choices** (features/choices.cpp, MP_TEXTBLOCK_01): batch spoken sorted by drawn key, e.g. "1: NOMBRE DEL
    DIVERGENTE. 2: … Con tiempo límite; por defecto: …", "Elegido: …" when one is picked (by key or timer). PC choice
    keys are the number keys 1–4; the drawn key is NOT iButtonID. F5 repeats the current choices.
  - **Virtual keyboard** (features/gesture.cpp, prompts::PerformCurrent): **Enter performs the most recent visible
    prompt** with the mod's own input. Mouse-motion actions = **hold LEFT button + drag** (verified: COGER = drag up,
    DEJAR = drag right, both istart+iwin; no-button drags only move the camera; right button = mind palace). Gyro =
    both buttons (tutorial text). Rotation / wiggle / hold / mash / key prompts implemented but NOT yet verified.
  - Autowalk arrival within 1.2 m, progress-based stuck detection ("Detenido a N metros"), then **auto-facing**
    (features/facing.cpp: closed-loop mouse yaw toward the target using the CAMERA_DIRECTOR locator, view = −Z, about
    24 mouse counts per degree) so the object's prompt comes into view. F9 faces the selected scanner item.
  - HUD watcher waits until two reads 400 ms apart are identical and non-empty (analysis panels type out slowly):
    the photo analysis is read in full.
  - Engine facts: GAME_CONFIG inst +0x7bc mouse-action sensitivity (1.0), +0x7c0 hold-button type (3); config
    commands SetDifficultyScriptTimerFactor_* / SetDifficultyParTimerFactor_* exist (possible QTE-time assist).
- Verified later in session 2 (2026-11-25):
  - **Hostage chapter played to its end** with mod controls only (scripted in tools/playtest/hostage_route.sh +
    autoplay.sh): captain talk, all negotiation choice batches, "hold Q" prompts, "MISIÓN FALLIDA", flowchart.
  - Points of interest from ACTION3D (world::Interactions, "sl…" locators: Terrace Door, Examine Dead Cop…) are the
    scanner's first source; GPS objective locators ("slGPS…") are listed at any distance as "Destino GPS …".
  - Autowalk: arrival at 2.5 m (closer and the prompt disappears); no auto-facing while a prompt is visible;
    119 m walk across the city to "Pinturas Bellini" incl. a crosswalk wait (Markus chapter).
  - Gestures verified: drag (take / put back / analyze / go out), **rotation = virtual stick: drag from centre to
    startStickRotation, then an arc of angleStickRotation** (open door, progress 0→1). Prompt progress is logged
    (QDF_setProgressValue hook). Hokami "look" prompts (Kara opening tutorial) show no progress for any input:
    treated as passive hints for now.
  - Analysis mode (MP_ANALYSE_RETICLE targets): assist written (Enter aims + holds LMB), not yet verified.
  - Review buffers: F2 / F3 previous / next, Shift+F2 switch (messages / subtitles); subtitles recorded, not spoken.
  - The game's bindings (options → CONTROLES → ATAJOS): W/A/S/D, Q, E, 1–4 dialogue, F contextual, "/" camera. The
    mod's F2, F3, F5–F9 and Enter do not collide.
  - Known gaps: Kara "boot" screen partly read; flowchart disclaimer popup (fixed by the show queue, untested);
    player handle can point at an unspawned character during intros ("Posición del jugador desconocida").
- Chapter 2 ("Matices de color", Markus) **completed blind** (tools/playtest/goto_item.sh, gps_step.sh,
  autoplay.sh): 119 m GPS walk, shop door rotation, connect, pay (hold F), take (counter-clockwise rotation), exit,
  protest scene (hold Q **while** mashing E — gestures now run concurrently), wait for bus (hold F), enter bus.
  GPS destinations already reached (≤ 5 m) are dropped from the scanner; the remaining ones are listed first.
- Chapter 3 (Kara, Todd's house) in progress: walk to Todd; **hold RMB (Kara's scan) first, it unlocks the chores**
  (tasks are then read: "TAREAS URGENTES… RECOGE LA BASURA"); garbage piles (scanner "RDCGarbage …"), bin, then
  "SACA LA BASURA" (outside) — continue from there. Mouse-button prompts without key text: Triangle (3) = left mouse
  button, R2 (8) = right mouse button (implemented, "ESCANEAR, mantén botón izquierdo" not yet seen again).
- **Crash fix (2026-11-25)**: a load-time crash (AV in the engine heap, exe+0x5a51cf) traced to held GFx Values
  of movies destroyed without QDF_OnRelease. Movies are destroyed on ANOTHER thread (not the Advance/main thread):
  the MovieImpl deleting dtor (vtable slot 0, exe+0x10b23d0) is hooked and only bumps a per-movie generation;
  every holder (screens Pending, prompts PendingShow, choices roots) records it and Forget()s (no release) stale
  Values. Not yet re-verified over many loads.
- Scanner categories: Shift+F6 cycles Lugares (interaction points + GPS) / Personajes / Objetos; F6 reads the
  current one. Objects can be ~100 entries in a house (too many to cycle comfortably: needs a better filter).
- Facing also aims the camera pitch (floor objects fell below the prompt screen zone).
- Game text language detected from the main menu labels (core/langdetect.inc, generated from the loc tables:
  5 short labels per language) and the mod's table switches to it.
- Prompt work (2026-11-25, verified in Kara's kitchen): prompts name their target ("USAR (RDCDishwasher)",
  "LIMPIAR (RDCGarbage Kitchen No Bin)") from the engine action with the same label + nearest point of interest or
  object; **F4 cycles the visible prompts** (nearest first) and Enter performs the chosen one; if that action is not
  interactive (only the engine's best action is), Enter first walks to 0.8 m ("Fuera de alcance; acercándose"); a
  chosen prompt that vanished is never replaced by another ("Esa acción ya no se muestra"). Look-at hints
  ("mantén Q para mirar", Hokami) rank last and release after 4 s (holding Q blocks walking). Gestures wait for a
  running camera turn. Mind-palace objectives are re-read in full on every open.
- Kara "A New Home" trash chore, game order: clean the kitchen pile ("LIMPIAR") → "METE LA BASURA EN UN CUBO" →
  take the kitchen can ("COGER (RDCTrash Bin)", object "Kitchen Trash Bin") → collect the bar ("RECOGER") and TV
  ("LIMPIAR") piles → "SACA LA BASURA". Where the trash goes out is not yet found (front door shows no prompt;
  outdoor targets are unreachable until a door is open). Optional: dishwasher (USAR + ESCANEAR → missing part).
- Autowalk: status 3 also means "path not computed yet" (grace 1.5 s); when the go-to cannot path (outdoors behind a
  closed door) it falls back to straight-line steering (facing + W), which walls stop.
- **Freeze bug found and fixed (2026-11-25)**: the old stop wrote req+0xdd = 1, which only PAUSES the engine go-to:
  Kara froze mid-step, kept ignoring W/RMB, and scripted scenes stalled (the "stuck at the front door" reports).
  Autowalk now stops with the engine's own function 0xc61e00(loco, 0) (re/NAV_RE.md). People are approached to
  1.3 m (Todd's meeting starts only on the porch), places/objects to 2.5 m. Arrival always turns the camera to the
  target (its prompt is drawn only on screen).
- **Enter after F8**: walking to a scanner place sets a focus; Enter then performs the drawn prompt whose engine action
  is at that place (not the nearest/most recent prompt), and if none is drawn walks to 0.8 m first ("Fuera de
  alcance; acercándose…"). F4-chosen prompts follow the action when the game re-shows it in another slot. Action
  labels learned from drawn prompts are kept in dbh_access/labels_<LANG>.txt (prefix "LIMPIAR: …" on places once
  known; labels attach to engine actions only near the player).
- **Crash diagnostics**: a BEX64 at an autowalk arrival was abort() inside the mod (faulting module DINPUT8.dll,
  offset 0x15b501 = ucrt abort). crash.cpp now logs a backtrace on SIGABRT / pure-call, writes
  dbh_access/DetroitAccess_abort.dmp, and logs every C++ exception thrown inside the mod with its type and stack
  (resolve offsets with the PDB). Not reproduced since. ProcDump cannot be used (game exits).
- Scripted replays (tools/playtest/kara_route.sh, use_item.sh, select_item.sh) are slow (~12 min) and flaky on
  prompt timing; prefer step-by-step driving.
- Known issues: Enter can fire before a prompt's label is read (gesture still right, speech empty); checkpoints reload
  to the chapter start, so test routes replay from there (tools/playtest/*.sh).
- Mod keys (gameplay): F2/F3 history (Shift+F2 buffer), F5 choices or visible prompts, F6 scan nearby, F7 / Shift+F7
  next / previous item, F8 walk to it (again = cancel; W/A/S/D cancel), F9 face it, Enter perform current prompt or
  analyse next clue.
- Test driving: `tools/playtest/to_game.sh [--nodeploy]` (relaunch → Continue → level loaded), keys.py also does
  `mouse:dx,dy`, `lmb`, `rmb:ms`. Menu keys are ignored right after the main menu appears and after the quit popup;
  retry. `python tools/entprobe.py` lists entities live.

## Game state on disk (important)

- Saves/options: `C:\Users\Nitropc\Saved Games\Quantic Dream\Detroit Become Human\S\76561198983806636\R\INTER_3\Default-cv1-sv7\Options\Options.qdsav`.
  The privacy-policy acceptance and first-boot language choice live there.
- **To replay the first-launch screens (privacy, then language/subtitles setup): move the whole `Options` folder
  away.** Removing only the .qdsav makes the game show a Win32 "Failed to read" error box instead.
- Save library in `saves\` (copy its Game/Meta/Options folders into the profile folder above):
  `00_options_after_firstboot` (session 1), `options_moved_aside` (session 1 Options),
  `01_firstboot_done_casual` (2026-11-25: privacy accepted, first boot done, Casual, prologue just started).
- `WindowInfo.JSON` in the game folder: DISPLAY_MODE 0 fullscreen / 1 borderless / 2 windowed. Currently 0 at
  2560x1600 (windowed 1600x1000 showed the same zoom problem, see above).
  Screenshots: `python tools/playtest/shot.py name` (brings the window to front, grabs the screen area).

## Screens seen so far (all Scaleform, all use QD_LIB_COMPONENTS)

1. Privacy policy (GLOBAL_PRIVACYPOLICY_01): text `GUI_PRIVACY_POLICY_SCREEN_CONTENT`, buttons READ / ACCEPT. **Must
   be accessible (user request).**
2. Shader compilation progress + android advert text (CyberLife store screen) — announce the % and text.
3. First boot (MENU_FIRST_BOOT): voice language, text language, subtitles, subtitle size, Continue. Enter did not
   continue in my test; find the right key.

## Next steps (in order)

0. Session 5 open issues (top of this file): time-limited 02K navigation + fight/marker verification, load-time GC
   crash, unlabelled prompts, flowchart list view. Keep authoring descriptions per chapter from captures
   (tools/playtest/capture.py running while playing without skipping cutscenes).
1. Play 02K "Stormy Night" (first timed fights / QTEs: verify fight prompts, timers, hold/mash). Replay 02C later for the full investigation
   (attic, reconstruction) - how do coke / blood clues become examinable? Verify: tutorial key names ("Tecla: X"),
   door detour on a real closed door, load-crash fix over many loads (crash dump if it recurs). Author descriptions for 01KA/01KB/01MB from
   shots/capture/ (index.tsv + images; anchor on subtitle keys via tools/scenes.py find).
   Verify: menu key gate (pause menu, flowchart Tab), EXIT logging.
2. Stormy Night (02K) and Partners (02C): first timed fights/QTEs and Connor investigation - verify prompts with
   timers, fight prompts (type 1), and the analysis assist; decide QTE assists (Casual difficulty first).
3. Room descriptions: RE SCRIPT_ZONE geometry (zone names are room names: "Todd's room", "Laundry", "Back yard")
   or author per-level room boxes; cutscenes without dialogue need a sequence-start hook.
4. Robustness: close-up views other than EXITGUI (book, pills: they end with a put-back drag); speaker names for
   subtitles (character hash -> name); scanner names from localized sources where the game has them.
5. Mod settings in the options UI; strings for all 25 languages (+ scene descriptions); README; remove discovery
   logging.
