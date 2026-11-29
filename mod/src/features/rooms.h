#pragma once
#include <string>
#include <vector>

#include "game/world.h"

// Room / door planner for buildings. Rooms are the level's room script zones (strips along walls and corridors:
// "Hall", "Storage", "Zlatko's room", "Corridor + Stairs"...; trigger zones "z..." and door sets excluded, zones of
// the same area merged); a point belongs to the room of its nearest zone point, or next to a door to the room on its
// side. Doors are the engine's door points ("sl...Door..." interactions, in pairs: "No Memory Store Door 01A" in the
// corridor, "...01B" in the storeroom); a pair joins the rooms on its two sides. Plan() is the shortest walk through
// that graph. Built for 05K Zlatko's house (2026-11-29), where several closed doors in a row cut the navmesh.
namespace dbha::rooms {

struct Door {
    std::string name;  // developer name of the door point ("slNoMemoryStoreDoor01B")
    world::Vec3 pos;
};

// The room containing p ("" when no room zone is near).
std::string RoomOf(const world::Vec3& p);
// Doors to go through, in order, from `from` to `to`; empty when they are in the same room or no route is known.
// Level designers keep one set of door points per phase of a chapter (05K: "NoMemory...", "Lost...", "Reset...";
// only the current phase's doors act): `prefer` lists first words of door names to take first ("NoMemory").
// `known`: door points whose own prompt was shown lately (names without "sl": "NoMemoryBigRoomDoor01A"); they rank
// above everything (05K: both "Lost" and "NoMemory" doors open in the memory phase, but not every door of a family).
// `avoid`: door points already tried on this route (left out). The route is the shortest walk, not the fewest doors.
std::vector<Door> Plan(const world::Vec3& from, const world::Vec3& to, const std::vector<std::string>& prefer = {},
                       const std::vector<std::string>& known = {}, const std::vector<world::Vec3>& avoid = {});
// "slNoMemoryStoreDoor01B" -> "NoMemory": the door point's family (its name up to the room / "Door" words).
std::string Family(const std::string& devName);
// Where a walk to another storey goes on this storey: the target itself when on the same storey, else the nearest
// stairs trigger zone shape on the player's storey.
world::Vec3 GoalOnStorey(const world::Vec3& me, const world::Vec3& target);
// The player stands in a doorway (within 1.2 m of a door's middle): `out` is 1.2 m out of it on the player's side,
// along the door's axis (05K, 2026-11-29: Kara wedged in the big room's door frame; the go-to "walked" without
// moving her and every steer detour stayed blocked).
bool StepOut(const world::Vec3& p, world::Vec3& out);
// Dev: logs every door point with the rooms it joins.
void DumpGraph();

}  // namespace dbha::rooms
