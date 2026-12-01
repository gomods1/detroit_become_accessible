#pragma once

// "Control is back" cue. A sighted player sees a cutscene end when the camera returns behind the character; a blind
// player heard nothing and waited (06CB: 45 s of silence after Hank's wallet scene, 2026-11-30). The engine's camera
// director says who drives the view (world::CinematicCameraLayers): after a cinematic camera (or a level load) the
// gameplay camera taking over for 1 s plays a short chime and queues "You're in control". Never interrupts speech.
// Seen once (02K intro): Kara's dinner call ran 8 s in the gameplay camera before she could walk.
namespace dbha::control {

void Tick();         // mod thread, every tick
void LevelLoaded();  // any thread: a chapter / checkpoint finished loading (features/scenes)

}  // namespace dbha::control
