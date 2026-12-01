#pragma once
#include <windows.h>

// Keeps the mod's own keys away from the game. The mod is the game's dinput8.dll proxy: after the real
// DirectInput8Create, the device vtable's GetDeviceState / GetDeviceData are hooked and the reserved scan codes are
// removed from keyboard reads (the game uses Tab to leave a magazine, 2026-11-27; the mod uses Tab for items).
// The mod itself reads keys with GetAsyncKeyState, which is unaffected.
namespace dbha::difilter {

// Called by the proxy with the interface the real DirectInput8Create returned.
void OnCreated(void* directInput);
// While true, the reserved keys are hidden from the game (default on). Gestures that must press a reserved key for
// a prompt (the game's own binding is Tab, for example) turn it off around the press.
void SetBlocking(bool on);
void Retry();
// Blocking applies only while gate() is true (the mod passes "no game menu is open").
void SetGate(bool (*gate)());                // after hooks::Init (DirectInput8Create may run before MinHook is ready)
bool IsReserved(int scan);  // scan code as gesture::Spec::scan
// A mod list (F1 help) is open: arrows, Home, End, Enter and Escape are hidden from the game too, in menus as well.
void SetModal(bool on);
bool Injecting();           // a gesture is pressing a reserved key: the mod ignores its own keys meanwhile

}  // namespace dbha::difilter
