#include "mod.h"

#include <windows.h>

#include "core/devflags.h"
#include "core/hooks.h"
#include "core/audio.h"
#include "core/input.h"
#include "core/log.h"
#include "core/difilter.h"
#include <cmath>
#include <cstdio>
#include "core/speech.h"
#include "core/text.h"
#include "features/assists.h"
#include "features/gesture.h"
#include "features/help.h"
#include "features/autowalk.h"
#include "features/trail.h"
#include "features/facing.h"
#include "features/analysis.h"
#include "features/preconstruct.h"
#include "features/reconstruct.h"
#include "features/choices.h"
#include "features/areas.h"
#include "features/control.h"
#include "features/subtitles.h"
#include "core/history.h"
#include <thread>

#include "features/prompts.h"
#include "features/rooms.h"
#include "features/scanner.h"
#include "features/screens.h"
#include "features/scenes.h"
#include "features/settings.h"
#include "game/as3bridge.h"
#include "game/gcwatch.h"
#include "game/gfx.h"
#include "game/uiframe.h"
#include "game/world.h"
#include "game/loc.h"
#include "game/objectives.h"
#include "game/sequences.h"
#include "game/selection.h"

namespace dbha::mod {

void Init() {
    gfx::InstallCrashReport();
    gcwatch::Install();
    as3::Install();
    uiframe::Install();
    objectives::Init();
    sequences::Init();
    selection::Init();
    loc::Init();
    screens::Init();
    prompts::Init();
    autowalk::Init();
    trail::Init();
    choices::Init();
    subtitles::Init();
    analysis::Init();
    preconstruct::Init();
    reconstruct::Init();
    scenes::Init();
    difilter::SetGate([] { return !screens::MenuOpen(); });
    assists::Init();
#ifdef DBHA_DEV
    settings::Init();  // the player's settings (Options, Detroit Access); after the features they apply to
    // Dev overrides of the timed-action setting (tests): dev flags qte_time_2 / qte_time_3.
    if (devflags::On("qte_time_2")) assists::SetTimeFactor(2.0f);
    if (devflags::On("qte_time_3")) assists::SetTimeFactor(3.0f);
#endif
}

// Keys follow the shared grammar of the access mods (START_HERE.md, sections 10.4 and 12):
// Ctrl+arrows review buffers; PageUp/PageDown scanner category, Tab/Shift+Tab its items; Enter performs the action;
// letters for actions (B walk, M face, as in the GTA mod); F1 help. The game itself uses W A S D, Q, E, F, 1-4 and
// the mouse; "/" is the game's own camera key, not the mod's.
// Development command channel: tools write dbh_access\dev_cmd.txt ("select <name part>", "dump"); the mod runs
// it once and deletes the file. Lets test scripts reach scanner items without cycling through every category.
// Development builds only (CMake DBHA_DEV).
void DevCommands() {
#ifdef DBHA_DEV
    static DWORD last = 0;
    DWORD now = GetTickCount();
    if (now - last < 300) return;
    last = now;
    std::wstring path = log::Dir() + L"dev_cmd.txt";
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return;
    char buf[512] = {};
    fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    _wremove(path.c_str());
    std::string cmd = buf;
    while (!cmd.empty() && (unsigned char)cmd.back() <= 32) cmd.pop_back();
    LOG("dev: %s", cmd.c_str());
    if (cmd.rfind("select ", 0) == 0) scanner::SelectMatching(cmd.substr(7));
    else if (cmd == "dump") scanner::DumpAll();
    else if (cmd == "players") world::LogPlayers();
    else if (cmd == "acts") {  // every ACTION3D interaction point / action the engine holds now
        world::Pose me;
        world::PlayerPose(me);
        for (auto& a : world::Interactions())
            LOG("act: '%s' label '%s' (%.2f, %.2f, %.2f) %.1f m vis %d inter %d", a.name.c_str(), a.label.c_str(), a.pos.x,
                a.pos.y, a.pos.z, std::hypot(a.pos.x - me.pos.x, a.pos.z - me.pos.z), a.visible, a.interactive);
    }
    else if (cmd.rfind("pose ", 0) == 0) {  // pose NAME: position and facing of characters whose name contains NAME
        std::string part = cmd.substr(5);
        for (uint32_t cid : {world::kCharacter, world::kScriptObject})
            for (auto& e : world::Instances(cid)) {
                world::Pose p;
                if (e.name.find(part) == std::string::npos || !world::EntityPose(e.object, p)) continue;
                LOG("pose: '%s' (%.2f, %.2f, %.2f) facing (%.2f, %.2f)", e.name.c_str(), p.pos.x, p.pos.y, p.pos.z, p.fx,
                    p.fz);
            }
    }
    else if (cmd.rfind("walk ", 0) == 0) {  // walk x y z: autowalk to a world point
        world::Vec3 t;
        if (sscanf_s(cmd.c_str() + 5, "%f %f %f", &t.x, &t.y, &t.z) == 3) autowalk::WalkTo(t, "dev point", 1.0f);
    }
    else if (cmd == "cfg" || cmd.rfind("cfgset ", 0) == 0) {  // GAME_CONFIG floats (difficulty factors); cfgset OFF VAL
        uintptr_t inst = world::GameConfig();
        unsigned off = 0;
        float val = 0;
        if (inst && sscanf_s(cmd.c_str(), "cfgset %x %f", &off, &val) == 2 && off >= 0x600 && off < 0x800) {
            *reinterpret_cast<float*>(inst + off) = val;
            LOG("cfg: +0x%x = %.3f", off, val);
        }
        for (unsigned o = 0x620; inst && o < 0x7c0; o += 0x10) {
            const float* f = reinterpret_cast<const float*>(inst + o);
            const uint32_t* u = reinterpret_cast<const uint32_t*>(inst + o);
            LOG("cfg +0x%03x: %8.3f %8.3f %8.3f %8.3f | %08x %08x %08x %08x", o, f[0], f[1], f[2], f[3], u[0], u[1], u[2],
                u[3]);
        }
    }
    else if (cmd.rfind("qtetime ", 0) == 0) assists::SetTimeFactor(float(atof(cmd.c_str() + 8)));
    else if (cmd == "timeobj") assists::DevDumpTime();
    else if (cmd.rfind("timescale ", 0) == 0) assists::DevSetScale(float(atof(cmd.c_str() + 10)));
    else if (cmd.rfind("msg ", 0) == 0) assists::DevSendMessage(cmd.substr(4));
    else if (cmd.rfind("investtime ", 0) == 0) assists::SetInvestigationMinutes(atoi(cmd.c_str() + 11));
    else if (cmd.rfind("seqwatch ", 0) == 0) sequences::DevWatch(cmd.substr(9));
    else if (cmd.rfind("seqdump ", 0) == 0) sequences::DevDump(cmd.substr(8));
    else if (cmd == "rooms") rooms::DumpGraph();
    else if (cmd == "zones") {  // every script zone with its shapes (centre, matrix axis lengths)
        for (auto& z : world::Zones(6)) {
            LOG("zone '%s' %zu shapes", z.name.c_str(), z.shapes.size());
            for (size_t i = 0; i < z.shapes.size(); ++i)
                LOG("  (%.2f, %.2f, %.2f) area %.2f", z.shapes[i].x, z.shapes[i].y, z.shapes[i].z,
                    i < z.areas.size() ? z.areas[i] : -1.0f);
            for (auto& p : z.samples) LOG("  sample (%.2f, %.2f, %.2f)", p.x, p.y, p.z);
        }
    }
    else if (cmd.rfind("plan ", 0) == 0) {  // plan x y z: the room / door route from the player (features/rooms)
        world::Vec3 t;
        world::Pose me;
        if (sscanf_s(cmd.c_str() + 5, "%f %f %f", &t.x, &t.y, &t.z) == 3 && world::PlayerPose(me)) {
            LOG("dev: player room '%s', target room '%s'", rooms::RoomOf(me.pos).c_str(), rooms::RoomOf(t).c_str());
            rooms::Plan(me.pos, t);
        }
    }
    else if (cmd.rfind("face ", 0) == 0) {  // face x y z: turn the camera at a world point
        world::Vec3 t;
        if (sscanf_s(cmd.c_str() + 5, "%f %f %f", &t.x, &t.y, &t.z) == 3) facing::Face(t);
    }
    else if (cmd.rfind("tr ", 0) == 0) {  // tr KEY: the game's translation (async: repeat the command)
        std::string t = loc::Translate(cmd.substr(3));
        LOG("dev: tr %s -> '%s'", cmd.substr(3).c_str(), t.c_str());
    }
#endif
}

// Backspace pressed the game's exit: 2.5 s later, still not back in free play with prompts drawn = the view has no
// exit yet (02C knife close-up, 2026-12-02: it stays until the blood sample is taken; the mod had said "leaving").
DWORD g_leaveCheckAt = 0;
void LeaveCheckTick() {
    if (!g_leaveCheckAt || LONG(GetTickCount() - g_leaveCheckAt) < 0) return;
    g_leaveCheckAt = 0;
    const bool freePlay = world::CinematicCameraLayers() == 0 && world::GameplayCameraInput() == 1;
    LOG("keys: Backspace check: free play %d, prompts %d", freePlay, prompts::AnyVisible());
    if (!freePlay && prompts::AnyVisible()) speech::Say(text::Mod("leave_stuck"));
}

void Tick() {
    LeaveCheckTick();
    assists::Tick();
    static bool audioUp = (audio::Init(), true);  // mod thread, not under the loader lock
    (void)audioUp;
    DevCommands();
    prompts::Tick();
    analysis::Tick();
    preconstruct::Tick();
    scanner::Tick();
    control::Tick();
    areas::Tick();
    if (!input::GameInFront()) return;
    if (help::HandleKeys()) return;  // F1 opens the help list; while it is open it owns the keys
    const bool ctrl = input::Ctrl(), alt = input::Alt(), shift = input::Shift();
    if (ctrl && !alt) {
        if (input::Pressed(VK_UP)) history::Move(-1);
        if (input::Pressed(VK_DOWN)) history::Move(1);
        if (input::Pressed(VK_LEFT)) history::NextBuffer(-1);
        if (input::Pressed(VK_RIGHT)) history::NextBuffer(1);
#ifdef DBHA_DEV
        // Development key: Ctrl+Shift+F12 says the speech backend.
        if (shift && input::Pressed(VK_F12))
            speech::Say("Detroit Access. " + speech::BackendName() + ". " + text::Language());
#endif
        return;
    }
    if (alt || difilter::Injecting()) {
        // 05C (2026-11-28): two Enters in the apartment did nothing and logged nothing; say why a key was dropped.
        if (input::Down(VK_RETURN)) LOG("keys: Enter ignored (%s)", alt ? "Alt held" : "mod injecting");
        return;
    }
    if (screens::MenuOpen()) {
        if (input::Down(VK_RETURN)) LOG("keys: Enter left to the game (menu open)");
        return;  // menus: the game owns the keys (Tab = statistics on the flowchart)
    }
    if (input::Pressed(VK_NEXT)) scanner::NextCategory(1);
    if (input::Pressed(VK_PRIOR)) scanner::NextCategory(-1);
    // Kara's quick-thinking view: Tab moves the reticle between the planned moves (the markers).
    if (input::Pressed(VK_TAB)) {
        if (preconstruct::Active()) preconstruct::Next(shift ? -1 : 1);
        else if (analysis::MarkerMode()) analysis::NextMarker(shift ? -1 : 1);
        else scanner::Select(shift ? -1 : 1);
    }
    if (!shift && input::Pressed('B')) {
        // B stops a search's walks too (05M Qr Code 03, 2026-11-28: the search started its next walk right after).
        if (autowalk::Active() || prompts::Searching()) {
            if (!autowalk::Active()) speech::Say(text::Mod("walk_cancelled"));  // between two of the search's walks
            autowalk::Cancel();
            prompts::CancelSearch();
            facing::CancelSteer();  // a search may be steering in a straight line
            scanner::StopFollow();
        }
        else if (facing::Steering()) facing::CancelSteer();
        else scanner::WalkToSelected();
    }
    if (!shift && input::Pressed('M')) scanner::FaceSelected();
    if (!shift && input::Pressed('O')) screens::ReviewObjectives();  // objectives + countdown (template rule 17: HUD)
    // Backspace leaves a search view the mod holds open with the right button (05M graffiti symbols).
    // In a preconstruction it rewinds the timeline instead.
    if (input::Pressed(VK_BACK)) {
        if (preconstruct::Active()) preconstruct::Rewind();
        else if (reconstruct::Active()) reconstruct::Leave();
        else {
            // The mod's own right-button views (05M graffiti symbols) let go of the button; a clue close-up the game
            // opened (02C bat, 2026-12-01) has no such hold and needs the game's exit too.
            if (analysis::SelectionView()) analysis::RequestLeave();
            // A clue close-up or a scripted look (02C, 2026-12-01: after the bat and the shower clues the camera stayed on
            // the bathroom wall and nothing left it): its exit prompt when drawn, otherwise the game's own exit key (Tab,
            // hidden from the game by the mod) held briefly. The game ignores Tab where nothing can be left.
            // Free play (gameplay camera, player in control): nothing to leave, say nothing.
            const bool freePlay = world::CinematicCameraLayers() == 0 && world::GameplayCameraInput() == 1;
            if (freePlay && !analysis::SelectionView()) {
                LOG("keys: Backspace in free play: nothing to leave");
            } else if (!prompts::LeaveView()) {
                LOG("keys: Backspace: the game's Tab (leave a view)");
                gesture::Spec g;
                g.kind = gesture::kKey;
                g.behavior = gesture::kHold;
                g.key = "Tab";
                g.scan = 0x0F;
                g.maxHoldMs = 1200;
                gesture::Perform(g);
                speech::Say(text::Mod("leave_view"));
                g_leaveCheckAt = GetTickCount() + 2500;
            }
        }
    }
    // Virtual keyboard: Enter performs the chosen / current prompt's gesture (drag, rotation, hold, mash, key).
    if (input::Pressed(VK_RETURN)) {
        LOG("keys: Enter (precon %d/%d, analysis %d, markers %d, prompt %d)", preconstruct::HasRoutes(),
            preconstruct::Active(), analysis::Active(), analysis::MarkerMode(), prompts::AnyVisible());
        if (preconstruct::HasRoutes() || (preconstruct::Active() && !prompts::AnyVisible())) preconstruct::Enter();
        else if (reconstruct::Active() && !prompts::AnyVisible()) reconstruct::Enter();
        else if (analysis::Active()) analysis::AnalyzeNext();
        else if (analysis::MarkerMode() && prompts::VisibleActions().empty()) analysis::NextMarker(1);
        // A choice on screen and no prompt: the scene waits for a number key; Enter repeats the choices instead of
        // searching around (03C reception: the search walked Connor away from "1: HABLAR").
        else if (!prompts::AnyVisible() && choices::SpeakCurrent()) LOG("enter: choices shown, repeated them");
        else {
            // A place / person / object chosen after the last walk target: Enter acts on it (walks, then performs
            // or searches its action). 03C: Tab to "Computer Connor", Enter searched around Hank, the B target.
            // A prompt announced after that choice is newer still: Enter performs it (05M gap, 2026-11-28: the
            // objective helper chose "Qr Code 08", then PRECONSTRUIR was drawn; Enter walked off toward the first).
            unsigned long announced = prompts::AnnouncedAt();
            bool promptNewer = announced && LONG(announced - scanner::ChosenTick()) > 0;
            if (scanner::ChosenSince(prompts::FocusTick()) && !promptNewer) {
                scanner::FocusSelected();
                // A magazine / close-up is open: leave it first (its exit prompt), then go (as B does).
                if (prompts::LeaveView()) {
                    std::thread([] {
                        Sleep(2000);
                        prompts::PerformCurrent();
                    }).detach();
                    return;
                }
            }
            prompts::PerformCurrent();
        }
    }
    // Arrow keys do a mouse-direction prompt ("mueve hacia abajo") in the direction pressed: the player makes the
    // move, a wrong arrow is a wrong move. Two arrows pressed together (within 80 ms) make a diagonal.
    {
        static DWORD arrowAt = 0;
        static int mask = 0;
        static const int kArrows[4] = {VK_UP, VK_RIGHT, VK_DOWN, VK_LEFT};
        for (int i = 0; i < 4; ++i)
            if (input::PressedEdge(kArrows[i])) {
                if (!arrowAt) arrowAt = GetTickCount();
                mask |= 1 << i;
            }
        if (arrowAt && GetTickCount() - arrowAt >= 80) {
            for (int i = 0; i < 4; ++i)
                if (input::Down(kArrows[i])) mask |= 1 << i;
            double x = ((mask & 2) ? 1 : 0) - ((mask & 8) ? 1 : 0), y = ((mask & 1) ? 1 : 0) - ((mask & 4) ? 1 : 0);
            arrowAt = 0;
            mask = 0;
            if (x != 0 || y != 0) {
                double deg = std::atan2(x, y) * 57.29577951308232;  // 0 = up, clockwise
                if (deg < 0) deg += 360;
                prompts::PerformDirection(deg);
            }
        }
    }
    // Moving by hand cancels an autowalk.
    // (Edges only, and not while the mod itself holds W to steer.)
    auto moved = [] {
        for (int k : {'W', 'A', 'S', 'D'})
            if (input::PressedEdge(k)) return true;
        return false;
    };
    if (!facing::Steering() && moved()) {
        if (autowalk::Active() || prompts::Searching()) {
            autowalk::Cancel();
            prompts::CancelSearch();
        }
        scanner::StopFollow();  // also between two of a follow's walks
    }
}

}  // namespace dbha::mod
