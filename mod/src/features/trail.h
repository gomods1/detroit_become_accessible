#pragma once
#include <vector>

#include "game/world.h"

// Breadcrumbs of where the player has walked in the current level. When the engine's navmesh go-to has no path
// although the player could walk there (02K, 2026-11-28: while Kara leads Alice by the hand every go-to to the
// ground floor fails, the stairs included), the walk retraces the player's own trail instead.
namespace dbha::trail {

void Init();
void Reset();  // a level was loaded: old crumbs belong to another map
// Waypoints along walked ground from `from` to near `target` (ending within ~3 m of it, on its storey). Empty when
// the trail does not connect them.
std::vector<world::Vec3> Route(const world::Vec3& from, const world::Vec3& target);

}  // namespace dbha::trail
