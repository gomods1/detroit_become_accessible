#pragma once
#include <string>

#include "game/world.h"

// Named areas of a level (rooms a sighted player tells apart by look: 06CB's "red room" and "blue room", whose names
// the game's own objectives use). The level data has no such areas (06CB's room script zones are a designer's
// "left room" / "middle room" and colour-cycle hubs), so they are authored: dbh_access\scenes\areas.txt, lines
//   <chapter> <area id> <x1> <z1> <x2> <z2> [<y min> <y max>]
// (world boxes measured in game; several boxes per area; the first box that holds a point wins, so list nested
// boxes first). An area's name and look are descriptions "AREA:<chapter>:<id>" in scenes/<LANG>.txt, the first
// sentence being the name ("Red room. Pink neon ...").
// Walking into an area (the player has control and stays 1 s): its whole description the first time since the load,
// its name afterwards. Queued, never interrupts. Scanner lines name the area of a thing in another area.
namespace dbha::areas {

void Tick();  // mod thread
// Name of the area holding p in the current chapter ("" when none / no areas).
std::string NameAt(const world::Vec3& p);
// The player's current area name ("" when none).
std::string Current();

}  // namespace dbha::areas
