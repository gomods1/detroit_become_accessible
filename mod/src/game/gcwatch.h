#pragma once

// Guard for the AS3 collector crash (exe+0x10543a0): Scaleform's release path must not push a node that is still
// linked in a running collection's working list onto a root list (see gcwatch.cpp).
namespace dbha::gcwatch {

void Install();  // before hooks::EnableAll

}  // namespace dbha::gcwatch
