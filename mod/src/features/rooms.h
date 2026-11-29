#pragma once
#include <string>
#include <vector>

#include "game/world.h"

// Room / door planner for buildings. Rooms are the level's room script zones (many shapes: "Hall", "Storage",
// "Zlatko's room", "Corridor + Stairs"...; trigger zones "z..." excluded), a point belongs to the room of its nearest
// shape on the same storey. Doors are the engine's door points ("sl...Door..." interactions: "No Memory Store Door
// 01B" = AL PASILLO); a door joins the two different rooms nearest to it. Plan() is a breadth-first search over that
// graph. Built for 05K Zlatko's house (2026-11-29), where several closed doors in a row cut the navmesh and the door
// detour tried one door at a time, often the wrong one.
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
std::vector<Door> Plan(const world::Vec3& from, const world::Vec3& to, const std::vector<std::string>& prefer = {},
                       const std::vector<std::string>& known = {});
// "slNoMemoryStoreDoor01B" -> "NoMemory": the door point's family (its name up to the room / "Door" words).
std::string Family(const std::string& devName);
// Where a walk to another storey goes on this storey: the target itself when on the same storey, else the nearest
// stairs trigger zone shape on the player's storey.
world::Vec3 GoalOnStorey(const world::Vec3& me, const world::Vec3& target);
// Dev: logs every door point with the rooms it joins.
void DumpGraph();

}  // namespace dbha::rooms
