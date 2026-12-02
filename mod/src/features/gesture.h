#pragma once
#include <functional>
#include <string>

// The mod's "virtual keyboard": performs the mouse gestures and key presses that the game's prompts ask for (on PC
// most interactions and QTEs are mouse drags in a direction, rotations, or fast drags with both buttons held), so a
// blind player triggers them with one key. Runs on its own thread; a new gesture replaces the running one.
namespace dbha::gesture {

enum Kind { kDrag, kRotate, kWiggle, kGyro, kKey, kLook };  // kLook: turn the camera (no button) toward angle
enum Behavior { kTap, kHold, kMash };

struct Spec {
    Kind kind = kDrag;
    Behavior behavior = kTap;
    double angle = 0;      // drag direction, degrees, 0 = up, clockwise
    double rotation = 0;   // rotation sweep, degrees, + = clockwise (HYPOTHESIS)
    double start = 0;      // rotation start angle (startStickRotation)
    std::string key;       // kKey: the drawn key label ("LMB" / "RMB" = mouse buttons)
    int scan = 0;          // kKey: scan code of the bound key (0x100 = extended); preferred over the label
    std::function<bool()> finished;  // true once the prompt succeeded / failed / hid (ends holds and mashes)
    int maxHoldMs = 30000;           // kHold: let go after this long even if `finished` never says so
    std::function<bool(float&, float&)> screenPos;  // kLook: the prompt's screen position (-1..1), false if gone
    std::function<bool()> found;  // kLook: another prompt is drawn (stops the camera scan of a look-around view)
    std::function<void(bool)> scanned;  // kLook: a camera scan started (false) ... ended with nothing found (true)
};

void Perform(Spec s);
// A hold gesture is running (composite actions: the game adds a second prompt while the first is held).
bool HoldActive();

}  // namespace dbha::gesture
