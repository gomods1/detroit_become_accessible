#pragma once

#include <string>

// Opt-in assists (template rule 22: off by default, chosen by the player, listed in the README).
namespace dbha::assists {

// More time for timed actions (QTE prompts and timed dialogue choices): while one is drawn, the engine clock runs
// this many times slower (the whole game: every countdown, the QTEs inside the game's own slow motion too), until
// it is answered or gone. 1 = off (the game's own timing). The game's own difficulty timer factors do not do this:
// they are 1.0 (their maximum) at every difficulty and did not change the 02C choice countdown (re/NAV_RE.md 9).
void Init();  // hooks the engine clock tick; before hooks::EnableAll
void Tick();  // mod thread, every tick: starts or ends the slow-down
void SetTimeFactor(float factor);
float TimeFactor();
bool Slowed();  // any thread: the slow-down is on now

// More investigation time: some investigations end when a partner loses patience (02C: Hank's "agenda", a chain of
// sequences; its last stage, 0201C_sHouseHankAgendaD, plays ~170 s and then Hank leaves the house). The game holds
// that stage itself while Connor analyses a clue, with the script messages HANK.AGENDA.PAUSE / RESUME. With this
// setting the mod sends the same PAUSE when the stage starts and RESUME after `minutes` of play (game clock, not
// counted while the game holds it itself), re-pausing when a script resumes it meanwhile. 0 = off.
// NOT WORKING YET (2026-12-04, re/NAV_RE.md 9c): nothing listens to HANK.AGENDA.PAUSE while stage D plays, and the
// game holds D during Connor's close-ups without any HANK.* message. Not on the settings page; dev command
// "investtime N" sets it for tests.
void SetInvestigationMinutes(int minutes);
// A cinematic sequence started (scenes, short name "0201C_sHouseHankAgendaD"). Mod thread.
void OnSequence(const std::string& sequence);
// Sends a script message the way the scripts' MESSAGE_SERVICE.DispatchMessage does (dev command "msg NAME"); queued,
// sent on the game thread at the next clock tick.
void DevSendMessage(const std::string& name);

void DevDumpTime();         // dev command "timeobj": the engine clock's values
void DevSetScale(float v);  // dev command "timescale X": write the engine time scale directly

}  // namespace dbha::assists
