# Detroit: Become Human — screen reader accessibility mod

Goal: a blind player can play Detroit: Become Human (DBH) from launch to the credits, with every screen, choice,
QTE and exploration section reachable and understandable through speech (NVDA/JAWS/SAPI via Prism).

Playbook: `START_HERE.md` in this repo (copied 2026-12-01 from `..\starting_points\START_HERE.md`, which replaced
template_generic.md; rules 0–25 are binding; reread section 0 at the start of a session). Genre template: none
(adventure: the playbook alone; section 13 covers the gameplay patterns). Inventory of screens and play modes:
`SCREENS.md`; audio cues: `CUES.md`. Read `STATUS.md` first, every session. Plan is in `ROADMAP.md`.

## Player / user

- The user builds accessibility mods with Claude (many shipped: gta_sa, sims2, bg3, …); Claude writes all code and
  drives testing. Blind players are the audience. Be concise and technical.
- The mod must ship localized in **every language the game supports** (user requirement, 2026-11-24; template rule 19).

## Game facts (recon, 2026-11-24; all verified from files unless marked HYPOTHESIS)

- Install: `S:\steam\steamapps\common\Detroit Become Human` (Steam app 1222140).
- `DetroitBecomeHuman.exe`: PE32+ x64, timestamp 1692212211, sha256
  `ecf52321921387e683904e089082d76b973326fc093af14e524056715519c1cf`, 57,986,328 bytes. **Build gate uses this hash.**
- SteamStub wrapper: entry point in `.bind` section (RVA 0x388e310). `.text` is **not** encrypted on disk (prologue
  counts normal), so static analysis of the file works.
- No game RTTI (only Havok / PlayFab / jsoncpp classes). Engine is Quantic Dream's proprietary engine.
- Graphics: Vulkan (`vulkan-1.dll`). Video: Bink 2. UI: **Scaleform GFx (AS3)** — many `flash.*` / `scaleform.gfx.*`
  strings. Scripting: **Lua 5.1** (bytecode `\x1bLuaQ` in BigFile class 0x3f, `FP_LUA_LISTENER`, `FP_LUALOG`).
- Frame phases enum string at .rdata 0x1da2340 (file offset) lists `FP_UI_UPDATE`, `FP_DIALOGDISPLAY`,
  `FP_USERACTIONDISPLAY`, `FP_USERACTION_ICONICLOOP`, `FP_SCRIPTTEXT`, `FP_INPUT`, `FP_PRESENT`, … (subsystem map).
- Other interesting .rdata strings: `EnableSubtitle`, `Subtitle`, `SubtitleLocKey`, `SelectMenuEntry`, `ShowCursor`.
- Input imports: `DINPUT8!DirectInput8Create`, `libpad.dll`/`libScePad.dll` (DualShock/DualSense), USER32 window
  messages, `GetKeyState`, `GetCursorPos`. HYPOTHESIS: keyboard read via DirectInput8.
- Injection route: **`dinput8.dll` proxy** (game imports only `DirectInput8Create`; dinput8 is not a KnownDLL).
  Alternatives: `WINMM.dll` (3 imports).
- `runtime.ini`: voice languages ENG JPN POL RUS FRE ITA GER SPA POR ARA BRA MEX; text languages ENG JPN POL RUS FRE
  ITA GER DUT DAN FIN NOR SWE SPA POR ARA GRE CZE HUN TUR CRO BRA MEX CHI KOR (24). Loc tables also contain `SCH`
  (simplified Chinese) and a stray `JAP` — so the mod's table targets these 25 codes.

## The game's own accessibility (rule 24) and online parts (rule 25)

From the options strings (GUI_MENU_OPTIONS_*, extract/loc): subtitles on/off and size (small/medium/large),
difficulty Casual / Experienced ("only available when no interaction is active"; what it changes is a HYPOTHESIS:
QTE timing - config commands SetDifficulty*TimerFactor_0..2 exist, STATUS session 14), key bindings
(primary/secondary per action), mouse sensitivity, invert axes, audio system presets (incl. headphones, night
mode), volume, text and voice language. No menu narration, text-to-speech, audio description or audio cues: the
mod covers all of that. The README should recommend Casual (rule 22: prefer the game's own options to assists).
Online: no multiplayer; the only online parts are the CyberLife survey / flowchart world percentages (read-only
statistics the mod reads aloud like any other text). Nothing for the mod to go inert for.

## Data files — see `FORMATS.md`

`tools/bigfile.py` reads the archives; `tools/loc.py` extracts every localization table to `extract/loc/<LANG>.json`
(gitignored, copyrighted — never ship). Subtitles, objectives ("THOUGHTS_*"), flowchart, observation (Connor's scan
labels) and menu strings are all there.

## Repository

Local git repo, branch `main` (user request 2026-11-28): commit at each verified step with a message saying what
was verified. `.gitignore` keeps copyrighted material (extract/, re/ except NAV_RE.md, saves/) and local data (dumps/,
shots/, build output) out; `.gitattributes` stores files byte-exact (`* -text`: .sh scripts must stay LF). Remote: public GitHub repo
https://github.com/gomods1/detroit_become_accessible (origin, created 2026-12-08); push after committing.

## Toolchain

- MSVC 2022 Community (`vcvars64.bat`) + CMake + Ninja (same as `..\gta_sa\build.ps1`). MinGW gcc also present.
- Python 3.14 (+frida 17.18, pymem). Run tools with `python -I`.
- Ghidra 12.1.3 (scoop, headless: tools/ghidra/), FFDec 26.3 (scoop), capstone (pip). Not installed: x64dbg, cdb, DIE, rizin.
- ProcDump (scoop sysinternals) is installed but **cannot be used**: the game exits when a debugger attaches, even
  after the main menu (SteamStub). Crash dumps would need WER LocalDumps (HKLM, admin: ask the user first).
- Prism: `C:\Users\Nitropc\code\libs\prism` (x64 dll fine — game is x64).
- Reusable native code: `..\gta_sa\core\src` (speech/Prism wrapper, log, buffers, input, loc, settings, help, hook).

Source map (which module owns which key / behaviour): `mod/src/MAP.md`. Translations: `tools/TRANSLATING.md`,
checked by `python -I tools/validate_lang.py` (all 25 languages present since session 13).

## Pitfalls met

- The game installs **no** Scaleform ExternalInterface handler (MovieImpl+0x248 null); the mod installs its own.
- AS3 ExternalInterface.call thunk is 0xf5d0b0; 0xef96d0 is the AS2 one (never called).
- Removing only Options.qdsav → Win32 'Failed to read' error box; move the whole Options folder to reset first launch.
- PrintWindow returns black for the windowed Vulkan surface; shot.py grabs the screen area instead.
- Python tools that import frida must run without `-I` (frida is in user site-packages).

- BigFile index and payload headers are **big-endian**, but `segs` chunk headers and `LOCALIZ_` tables are
  **little-endian**.
- `segs` chunk data base is 16-byte aligned after the chunk table (not directly after it).
- LOCALIZ_ voice-link records have a 1-byte "has link" flag; text-only languages (DUT, …) have 0 and no payload.
- Folder `extract/` and `re/` hold copyrighted extracted material: never commit or ship.
- Scene descriptions anchor on cinematic sequences (SEQ:) and videos (VID:), not on subtitles: blind players hear the voices; every cinematic needs a description (user, 2026-11-28).
- **Describe as you go** (user, 2026-12-01): a chapter is not done until its cinematics are described. Every play
  session runs tools/playtest/capture.py, and the same session authors descriptions for what was captured (agent from
  shots/capture/<ch>, then translator agents) and runs tools/coverage.py: "seen, not described" stays 0 for what was
  played. Deferring this left 01MB, 02C, 03M with 0 descriptions and 06CB silent for 3 sessions.
- TaskStop on a background shell loop does not kill its children: playtest loops kept relaunching the game over each
  other. After stopping one, kill leftover `sh tools/playtest/...` processes (ps -ef | grep playtest).
- NVDA add-on update dialogs can take the foreground (keys.py: "game not in front"); close them with WM_COMMAND on
  their No button (id 5104) only: 5001 opened the add-on store on 2026-11-29 (see below).
  The "Actualizaciones de complementos disponibles" variant (2026-11-29, session 17) has three buttons all with id 5001
  (Store / Update all / Close), no 5104, and ignores WM_CLOSE: ask the user to close it.
- deploy.ps1 fails while the game runs (dinput8.dll in use): stop the game first, or the old build stays.
- **Movie affinity (rule for all AS3 code)**: touch a Scaleform movie's objects only while that movie runs on this
  thread (uiframe::Current: its Advance, its ExternalInterface calls, its destructor). The game runs movies' AS3 on
  two threads (render thread Advance, main thread QDF_* calls); cross-movie access from a frame callback raced the
  game and caused the load crash. Frame callbacks get the advancing movie: handle only its objects. Hand held values
  back with gfx::Drop, never reset() them from another movie's context.
- AS3 GC load crash (exe+0x10543a0, while MENU_SURVEY_TADIDAS / MENU_OPTIONS are destroyed at a level load): caused
  by cross-movie access from frame callbacks (see movie affinity above), fixed session 10 (30/30 clean loads).
  Re-measure after any AS3-touching change: tools/playtest/crashloop_vanilla.sh 10 (CONTINUAR) and crashloop.sh. Never edit a .sh script while it runs
  (sh reads it as it goes): restart the loop instead.
- Line endings: files keep the ending the repo stores (`git ls-files --eol`; analysis/prompts/scanner.cpp are CRLF,
  the rest LF). Python edit scripts: read/write bytes and restore the ending; never `sed -i` an insert into a CRLF
  file. A mixed working tree makes `git diff` show whole-file rewrites.
- Interactive sequences (examine close-ups) start their clip when the player comes near, not when they act: anchor a
  close-up description on USE:<sequence> (fires at the camera take-over after the prompt), never SEQ: (2026-12-06,
  02C magazines spoken 10 m away). tools/seqfree.py lists SEQ: descriptions that fired while the player was free.
- Sequence names: sequences::Short strips `DETROIT_`, and a name with no chapter part stays bare ("sMWhereAreYouGoing"):
  write SEQ keys exactly as the mod logs them ("scenes: sequence ..."), never from re/story_sequences.txt names.
- Story coverage (what was played / described / never seen): `python -I tools/coverage.py` -> COVERAGE.md;
  update tools/played.txt when a chapter is played.
- Saves are TWO folders under ...\R\INTER_3: Default-cv1-sv7 (chapters, flowchart, Options) and Checkpoints-cv1-sv7
  (Checkpoint.qdsav). CONTINUAR picks the chapter save with the newest FILE TIME: back up and restore with
  `cp -rp` (keep times); a plain copy made CONTINUAR load 01C (2026-11-29). Steam Cloud syncs both folders.
- Build with VS 2022 vcvars (C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat):
  mod/build is configured for MSVC 14.44; VS 18's vcvars gives STL1001 errors. Then cmake --build mod/build.
- NVDA "Actualizaciones de complementos disponibles": WM_COMMAND 5001 opened the add-on STORE (2026-11-29), which
  ignores WM_CLOSE / IDCANCEL / Escape from outside: ask the user to close NVDA windows.
- Steam Cloud re-adds a chapter save that a restore removed (0601C came back at launch, CONTINUAR loaded it):
  after restoring saves, `touch -d` every chapter file newer than the one to resume (2026-11-29).
- `far` / `near` are macros from the Windows headers: never use them as identifiers (C2513).
- Navmesh blockers the designers left (05K "zblocker Stairs (DET-88808)", reset-branch "zReset*Blocker",
  "zBlock_CapsuleChanged") block the engine planner, not the character: autowalk routes through stairs zones and
  path-probes while steering. A go-to toward a point off the floor can push the player through a wall (fell off
  the level in 05K): never project a target onto another storey's floor.
- Room script zones are not volumes you can test a point against: each "shape" is a thin strip (1-3 m2) along a wall
  or a corridor; world::Zones(n) samples n points inside each with the engine's own sampler (shape vtbl+0x3d0). Some
  zones are door sets ("Upstairs": a shape at every door) and room names starting with 'Z' are rooms ("Zlatko's
  room"), not trigger zones. Door points come in pairs across a door ("...01A" / "...01B"): classify rooms 0.8 m out
  on each side (features/rooms).
- The game only advances while its window is in front: wait loops that keep it focused (keys.py with no key) let
  countdowns run; a terminal in front pauses the game (05K timer).
- Chapter select only lists finished chapters: an unfinished chapter's earlier checkpoints cannot be reloaded;
  CONTINUAR resumes at the last flowchart state.
- Chapter codes can carry a variant letter ("06CA", "06MB", "01KB"): the character letter is code[2], never the last
  letter (KeyInChapter dropped every 06CA objective until session 17). Objective keys THOUGHTS_<0601C>_... use it.
- Tab, Page Up/Down, B, M, O, F1 are hidden from the game (core/difilter). To press the game's own Tab (leave a
  magazine / reconstruction) use a gesture with scan 0x0F: gesture's label lookup does not know "Tab".
- 06CB timers count game time, which only runs while the game window is in front: slow step-by-step keying from the
  terminal is fine, but anything done in game (walks ~2 s/m in the club) counts. Hank's "one more minute" after
  CONTINÚA is 60 s with no HUD.
- **Never solve the game for the player** (user, 2026-11-30). Decoys / correct choices are often readable in the
  level's Lua (extract/lua, tools/luadis.py -s): use that only to drive tests and to understand what a sighted player
  perceives. Never ship it as hints (scenes/hints.txt), hidden places (scenes/hide.txt) or assists that pick the
  answer: give the player the information a sighted player sees (positions, descriptions) and let them decide.
  Assists find what is visible and stop there; the player performs the action (reconstruction: Enter finds, Enter acts).
- The game starts without Steam (exe launched directly with env SteamAppId=1222140): use it when Steam is busy
  elsewhere (`DBH_LAUNCH=direct` for tools/playtest/restart.ps1 and load_checkpoint.sh).
- Development runs are silent: dbh_access\dev_flags.txt holds `speech_log_only` (speech only logged, no Prism; the
  fallback TTS without NVDA was very slow and cost processing time, user 2026-11-30). Remove the line to hear speech.
  Read results from the log (`Spoke:` lines). If the game will not start, Steam is signed in on another machine.
- Claude Code started as a service runs in Windows session 0 ("Services", tasklist): the game it launches has no
  desktop (no foreground, keys.py "game not in front", no screenshots). Check `query session` / tasklist before
  launching; game tests need Claude Code started from the user's desktop (console session 1). (2026-12-01)

- 01C (and any chapter with letterless scripts "0101_s..."): Allen's talk is enabled only after Connor walks
  through the radio strip ZSwatCaptainAtP1radio in the hall; autowalk can route around it. Story trigger zones
  are thin strips: walk the way a sighted player does when a scene does not start. (2026-12-01)
- Injected keys (SendInput arrows / Enter) were once swallowed system-wide by another program's hook while F-keys
  passed: probe with GetAsyncKeyState (scratchpad asyncprobe) before blaming the mod; it cleared by itself.
- When the game seems to ignore keys or the mouse, first check that its window is in front (user, 2026-12-01: "the
  game had lost focus"): a 02C reconstruction looked impossible to leave or turn; with focus, Backspace and mouse
  turns worked. Never probe input with SendInput while another window is in front (it types there).
- **Focus the game with a real click after launch** (user, 2026-12-02): SetForegroundWindow alone left injected arrows /
  Home / Enter swallowed system-wide (letters, F-keys passed); restart.ps1 runs `keys.py focusclick` during the logos.
  Never click with a menu button focused (it presses it). This was sessions 23-24's "other program's keyboard hook".
- Timed sections (02C investigation): `k.sh` with P=1 (or `keys.py away`) puts another window in front after each
  command so the game clock only runs while acting. Coding with the game in front lets the clock run out.
- Prompt fDistance (GLOBAL_ACTION_01) is the camera's distance to the action, not the player's.
- **Build from Git Bash with `cmd //c 'mod\build.bat'`** (2026-12-02; from PowerShell the deps check fails): ninja had no header dependencies for ~10 objects (cl's
  Spanish /showIncludes prefix garbled by some consoles), so a header change left stale objects (gesture::Spec member
  added, reconstruct.cpp not rebuilt -> crash in ~Spec). build.bat rebuilds from scratch when any object lacks deps.
- Look-around views (look icon angle always 330 = not a direction): clues can sit far down (02C statue ~1000 mouse
  counts below eye level); the Enter scan sweeps rows to +1200 / -800.
- Timed dialogue choices last ~5 s (02C report): send the answer key right after "choices: 1 read" appears in the log;
  a key sent while the game is paused (P=1) lands before the choice is drawn.
- Look-around views (fixed analyse camera, "look up-left" hint with no anchor on screen) hide ANALIZAR until the
  camera points at the clue: the mod scans the camera on Enter. The 02C shower view has none found yet (STATUS 25).
- Script messages (re/NAV_RE.md 9c): send them only inside the game's own messaging (the script DispatchMessage hook,
  after sequence events); from the engine clock tick the game hung. FUN_1404368c0 returns a registry entry: the
  message service is *(entry+0x160) / the DispatchMessage handler's `this`. Frida hooks on those hot paths stalled
  the game until detach (2026-12-04).
