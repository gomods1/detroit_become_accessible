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
// The GS_GAME_CONFIG service instance (difficulty factors: +0x768 PAR / +0x774 dialog / +0x780 mash / +0x7a8 script
// timers, three floats each, one per difficulty; handlers of the SetDifficulty*Factor_N config commands). 0 if absent.
uintptr_t GameConfig();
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
// Who drives the camera. The CAMERA_DIRECTOR object (class 0x106c, one per level, ctor FUN_1409cd6d0; it owns the
// CAMERA_DIRECTOR_ciGameplayTriggerEntity locator) holds 4 camera layers of 0x78 bytes at +0x530; a layer's +0x10
// is the camera object a cinematic sequence pushed. All four null = the gameplay camera system has the view
// (verified 2026-12-01: 06CB intro and car exit, 02K intro, crime-scene argument; mind palace and pause menu leave
// them null). Returns how many layers are set, or -1 when there is no director (loading, menus).
int CinematicCameraLayers();
// Director byte +0x894 (same at +0xa9c): 1 while the player has the gameplay camera and the character, 0 through
// cinematics and while scripts still hold the player after the camera came back (meaning from behaviour; the writer
// is not decompiled). Verified 2026-12-01: 02K intro, set 7.5 s after the camera came back, when Kara could first
// walk; 02C bar intro, stays 0 in the 3.5 s gap between two cinematics (Connor could not move) and is 1 in the bar;
// 06CB car exit, set ~3 s after the camera came back. -1 without a director.
int GameplayCameraInput();

}  // namespace dbha::world
