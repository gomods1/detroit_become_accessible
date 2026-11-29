#pragma once
#include <cstdint>
#include <string>
#include <vector>

// The engine's script entities (characters, objects, locators) read straight from memory: class table, per-class
// instance chains, scene-node world matrices. Offsets: re/NAV_RE.md (verified live 2026-11-25). Every read is
// SEH-guarded; nothing is cached across calls (records are freed on scene change).
namespace dbha::world {

struct Vec3 {
    float x = 0, y = 0, z = 0;  // y is up, metres
};

struct Pose {
    Vec3 pos;
    float fx = 0, fz = 1;  // horizontal forward (the node's Z row, verified by walking)
    float fy = 0;          // vertical component of the full forward vector (camera pitch)
};

struct Entity {
    std::string name;  // developer name, e.g. "DeadCop01"
    uint32_t classId = 0;
    uintptr_t object = 0;
    Vec3 pos;
};

enum ClassId : uint32_t {
    kCharacter = 0xfa6,
    kScriptObject = 0xfa5,
    kScriptLocator = 0x11da,
    kScriptZone = 0xfc5,
    kAddress = 0xfe8,
};

bool PlayerPose(Pose& out, uintptr_t* playerEntity = nullptr);
void LogPlayers();  // dev command "players": the player records the engine holds

// ACTION3D points of interest and prompts (re/NAV_RE.md section 6, verified 2026-11-25): manager *(0x2b43fc0) →
// contexts (+0x18 array) → groups (+0xb0, next +0x10) → actions (+0x78, next +0x10). The long-lived "sl…" actions
// name the interactable spots (slTerraceDoor) with their locator position; while usable, an action has an
// activation config with the label key.
struct Interaction {
    std::string name;   // locator dev name, e.g. "slTerraceDoor" (may be empty for transient prompts)
    std::string label;  // "GUI_ACTION_GOOUT" while an activation config is attached
    Vec3 pos;
    bool visible = false, interactive = false;
};
std::vector<Interaction> Interactions();
// Gameplay camera: the SCRIPT_LOCATOR "CAMERA_DIRECTOR…" follows it; its node's Z row points back at the camera, so
// the horizontal view direction is -Z (verified 2026-11-25 by turning the mouse).
bool CameraPose(Pose& out);
std::vector<Entity> Instances(uint32_t classId);
// Script zones (SCRIPT_ZONE): the level's trigger volumes ("zStudioPlaceCarl": pushing Carl's wheelchair into it
// starts the studio scene). Only the shapes' centres are known (their extents are not reverse-engineered yet).
struct Zone {
    std::string name;
    Vec3 center;               // mean of the shape centres
    std::vector<Vec3> shapes;  // each shape's centre
    std::vector<Vec3> sizes;   // each shape's world-matrix axis lengths (always 1: sizes live in the shape object)
    // With samplesPerShape > 0: random points inside each shape (the engine's own sampler, shape vtbl+0x3d0, the one
    // CONTROLLER_ENTITY_GOTO_ZONE uses; world coordinates, re/NAV_RE.md 7) and each shape's area (vtbl+0x3d8).
    std::vector<Vec3> samples;
    std::vector<float> areas;
};
std::vector<Zone> Zones(int samplesPerShape = 0);
bool EntityPose(uintptr_t entity, Pose& out);

}  // namespace dbha::world
