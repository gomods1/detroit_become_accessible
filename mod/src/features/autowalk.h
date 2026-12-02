#pragma once
#include <string>

#include "game/world.h"

// Makes the player character walk to a point with the engine's own navmesh go-to (the request the game builds
// when the player walks up to an interaction, FUN_140871e60; re/NAV_RE.md). Requests are queued from any thread
// and issued on the game's main thread (the Scaleform Advance thread is the main thread, verified 2026-11-25).
namespace dbha::autowalk {

void Init();
// onFloor: the target stands on the floor (a person): approach points keep its height instead of looking for the
// floor below it (which, for someone upstairs, is the storey below).
void WalkTo(const world::Vec3& target, const std::string& name, float arrive = 2.5f, bool onFloor = false);  // any thread
// Right after WalkTo: on arrival turn the camera to `look` instead of the walk's target (a spot in front of a
// graffiti: look at the graffiti, whose prompt shows only while it is on screen).
void LookOnArrival(const world::Vec3& look);
// Right after WalkTo: the walk says nothing (start, arrival, stopped short, steering): a follow's re-walks.
void QuietNext();
// Right after WalkTo: more places to try when the target has no path, after the points around it (the script zones
// of a graffiti behind a fence: one is on the street side, where its prompt is offered).
// near_: spots near a target that may be shut away (a person behind a cordon): reaching one is "stopped N m away".
void AddApproaches(const std::vector<world::Vec3>& pts, bool near_ = false);
unsigned long StartedAt();  // GetTickCount when the current walk started (0: none yet)
void Cancel(bool quiet = false);  // any thread; quiet: no "walk cancelled" (the mod's own stop)
// Restarts the walk cancelled within the last `withinMs` (a choice stopped it but turned out optional). Any thread.
bool ResumeRecent(unsigned long withinMs);
bool Active();
// The current walk's target (false: no walk). Any thread.
bool CurrentTarget(world::Vec3& out);
// The engine found no path since `tick` (GetTickCount): a closed door or an unreachable spot.
bool PathFailedSince(unsigned long tick);
// Called on the main thread when the engine finds no path to a walk's target (a closed door on the way). Returning
// true means the handler took over (it opens a door, then walks again); false falls back to straight-line steering.
using PathErrorHandler = bool (*)(const world::Vec3& target, const std::string& name, float arrive);
void SetPathErrorHandler(PathErrorHandler h);

}  // namespace dbha::autowalk
