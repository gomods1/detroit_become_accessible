#pragma once

// "Control is back" cue. A sighted player sees a cutscene end when the camera returns behind the character; a blind
// player heard nothing and waited (06CB: 45 s of silence after Hank's wallet scene, 2026-11-30). The engine's camera
// director says who drives the view (world::CinematicCameraLayers) and whether the player has the gameplay camera
// and the character (world::GameplayCameraInput). After a cinematic camera (or a level load), once both say "player"
// for 0.5 s: a short chime and a queued "You're in control". Never interrupts speech. The camera alone came 5-8 s
// early (02K) and fired between two cinematics (02C); tests: STATUS.md session 21.
namespace dbha::control {

void Tick();         // mod thread, every tick
void LevelLoaded();  // any thread: a chapter / checkpoint finished loading (features/scenes)

}  // namespace dbha::control
