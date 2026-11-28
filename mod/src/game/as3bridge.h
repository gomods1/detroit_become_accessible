#pragma once
#include <functional>
#include <string>

#include "game/gfx.h"

// The ActionScript bridge. At load time every UI movie's bytecode is patched (game/abc.h) so that selected methods
// report to the mod through ExternalInterface.call("DBHA_<event>", this, ...). This module installs the load-time
// patch and receives those calls (on the game's UI thread, inside the AS3 call).
namespace dbha::as3 {

void Install();  // call before hooks::EnableAll

using Handler = std::function<void(void* movie, const gfx::Value* args, unsigned argc)>;
void On(const std::string& callback, Handler h);  // e.g. On("DBHA_focus", ...); several handlers may share a name

}  // namespace dbha::as3
