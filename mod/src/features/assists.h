#pragma once

// Opt-in assists (template rule 22: off by default, chosen by the player, listed in the README).
namespace dbha::assists {

// More time for timed actions (QTE / "PAR" prompts and timed dialogue choices): the game's own difficulty timer
// factors (GAME_CONFIG +0x768 PAR, +0x774 dialog; one float per difficulty, set from each chapter's data at load,
// 1.0 at most in the game's data) multiplied by this factor. 1 = off (the game's own timing).
void Init();  // hooks the game's difficulty-settings loader; before hooks::EnableAll
void SetTimeFactor(float factor);
float TimeFactor();

// Mod thread, every tick: keeps the factors applied (a chapter load writes the game's values back).
void Tick();

}  // namespace dbha::assists
