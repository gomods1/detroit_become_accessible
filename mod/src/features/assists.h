#pragma once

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

void DevDumpTime();         // dev command "timeobj": the engine clock's values
void DevSetScale(float v);  // dev command "timescale X": write the engine time scale directly

}  // namespace dbha::assists
