#pragma once
#include <windows.h>

// Keyboard state for the mod (template 12). Polled with GetAsyncKeyState once per mod tick, only while the game
// window is in front. Suppression of keys the mod claims is added once the game's input paths are verified.
namespace dbha::input {

HWND GameWindow();  // the game's top-level window (found by enumeration), or null
bool GameInFront();
void Frame();
bool Down(int vk);
bool Pressed(int vk);      // went down this tick, with auto-repeat after 400 ms
bool PressedEdge(int vk);  // went down this tick (no key repeat)
bool Ctrl();
bool Shift();
bool Alt();

}  // namespace dbha::input
