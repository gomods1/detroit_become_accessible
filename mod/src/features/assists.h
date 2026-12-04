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
// sequences; its last stage, 0201C_sHouseHankAgendaD, plays ~160 s and then Hank leaves the house). The game holds
// that stage itself while Connor is in a clue close-up. With this setting the mod holds it the same way for
// `minutes` of free play once it starts (sequences::SetHold: game time, not counted while the game holds it
// itself), then lets it play on. 0 = off. Settings page; dev command "investtime N".
void SetInvestigationMinutes(int minutes);
int InvestigationMinutes();

void DevDumpTime();         // dev command "timeobj": the engine clock's values
void DevSetScale(float v);  // dev command "timescale X": write the engine time scale directly

}  // namespace dbha::assists
