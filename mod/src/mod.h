#pragma once

// Feature layer. Init installs hooks (before EnableAll); Tick runs on the mod thread (~60 Hz).
namespace dbha::mod {

void Init();
void Tick();

}  // namespace dbha::mod
