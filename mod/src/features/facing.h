#pragma once
#include <vector>

#include "game/world.h"

// Turns the gameplay camera toward a point with relative mouse moves (closed loop on the camera locator), so the
// interaction prompts of the thing in front appear. Runs on its own thread; a new call replaces the previous one.
namespace dbha::facing {

void Face(const world::Vec3& target);
bool Busy();  // a facing turn is moving the mouse (gestures must wait: mixed motions fail prompts)
// Fallback when the engine's go-to cannot path (e.g. while carrying something): keep the camera aimed at the
// target and hold the forward key (movement is camera-relative) until within 2.5 m, stuck, or cancelled. Straight
// line only, no obstacle avoidance. Speaks the outcome.
void SteerTo(const world::Vec3& target);
// The same along walked waypoints first (trail::Route): stairs and corridors the navmesh go-to refuses.
void SteerVia(const std::vector<world::Vec3>& via, const world::Vec3& target);
// Holds the move keys toward a point for `ms` (or until within 0.3 m), silently: a short step out of a spot where
// the go-to cannot move the character (wedged in a door frame). Replaces a running steer.
void Nudge(const world::Vec3& target, unsigned long ms);
void CancelSteer();
bool Steering();

}  // namespace dbha::facing
