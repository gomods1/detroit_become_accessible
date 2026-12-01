// Ported from ..\gta_sa\core\src\audio.cpp (2026-11-28): own miniaudio output stream, synthesised cues.
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#define MA_NO_GENERATION
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#include "core/audio.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "core/log.h"

namespace dbha::audio {
namespace {
constexpr float kPi = 3.14159265f;
constexpr int kRate = 48000;
constexpr int kMaxVoices = 48;

enum Wave { Sine, Tri, Square, Saw, Noise, Bell, Click };

struct CueDef {
    std::string name, family;
    Wave wave;
    float freq;      // Hz
    float durMs;     // note length
    float attackMs, releaseMs;
    float sweep;     // relative frequency change over the note (+0.5 = up a fifth-ish)
    float gain;
    float freq2 = 0; // second partial / second note (0 = none)
};

// Cue set ported from gta_sa (tune with the player). Mid-high frequencies cut through music and voices.
std::vector<CueDef> kCues = {
    {"beacon", "guidance", Sine, 880, 70, 3, 50, 0, 0.55f},
    {"beacon_near", "guidance", Sine, 1175, 60, 3, 40, 0, 0.55f},
    {"arrive", "guidance", Sine, 660, 260, 5, 120, 0.5f, 0.6f, 990},
    {"path_tick", "guidance", Click, 2400, 6, 0, 4, 0, 0.5f},
    {"ped", "scan", Tri, 620, 60, 4, 40, 0, 0.45f},
    {"hostile", "combat", Square, 330, 90, 3, 50, -0.1f, 0.35f},
    {"cop", "combat", Square, 470, 90, 3, 50, 0.1f, 0.35f},
    {"vehicle", "scan", Noise, 1800, 110, 20, 70, 0, 0.35f},
    {"pickup", "scan", Bell, 1320, 160, 2, 140, 0, 0.5f},
    {"marker", "scan", Sine, 740, 90, 4, 60, 0.2f, 0.5f},
    {"door", "scan", Tri, 520, 120, 5, 80, -0.3f, 0.5f},
    {"wall", "sensors", Noise, 900, 35, 2, 25, 0, 0.35f},
    {"drop", "sensors", Saw, 300, 160, 5, 100, -0.5f, 0.35f},
    {"danger", "urgent", Square, 900, 260, 3, 80, -0.6f, 0.45f},
    {"target_on", "combat", Bell, 1760, 90, 1, 70, 0, 0.5f},
    {"hit", "combat", Click, 3000, 8, 0, 6, 0, 0.6f},
    {"detent", "guidance", Click, 1800, 5, 0, 3, 0, 0.45f},
    {"ui_ok", "ui", Sine, 1046, 70, 2, 50, 0.1f, 0.4f, 1318},
    {"ui_error", "ui", Square, 300, 140, 3, 60, -0.3f, 0.3f},
    {"control", "ui", Bell, 784, 220, 2, 160, 0, 0.45f, 1175},  // gameplay camera back after a cinematic
};

struct VoiceState {
    bool active = false;
    const CueDef* def = nullptr;
    std::string id;           // empty = one-shot
    float x = 0, y = 1, z = 0, gain = 1;
    float intervalS = 0;      // repeating voices
    double t = 0;             // seconds since note start
    double sinceNote = 0;
    double phase = 0, phase2 = 0;
    float lp = 0;             // low-pass state
    float curL = 0, curR = 0; // smoothed gains
    DWORD lastUpdate = 0;
    uint32_t rng = 1234567;
};

std::mutex mu;
VoiceState voices[kMaxVoices];
ma_device device;
std::atomic<bool> ready{false};
std::atomic<float> master{0.8f};
std::atomic<bool> silenced{false};
std::map<std::string, float> familyVol;

const CueDef* Find(const std::string& n) {
    for (auto& c : kCues)
        if (c.name == n) return &c;
    return nullptr;
}

float Env(const CueDef& d, double t) {
    double a = d.attackMs / 1000.0, dur = d.durMs / 1000.0, r = d.releaseMs / 1000.0;
    if (t < 0) return 0;
    if (t < a) return (float)(t / (a > 0 ? a : 1));
    if (t < dur) return 1;
    double k = (t - dur) / (r > 0 ? r : 0.001);
    return k > 5 ? 0.f : (float)std::exp(-k * 3);
}

float Osc(VoiceState& v, const CueDef& d, double freq) {
    double inc = freq / kRate;
    v.phase += inc;
    if (v.phase >= 1) v.phase -= 1;
    float s = 0;
    switch (d.wave) {
        case Sine: s = std::sin(2 * kPi * (float)v.phase); break;
        case Tri: s = 4 * std::fabs((float)v.phase - 0.5f) - 1; break;
        case Square: s = v.phase < 0.5 ? 0.6f : -0.6f; break;
        case Saw: s = (float)(2 * v.phase - 1) * 0.7f; break;
        case Noise: {
            v.rng = v.rng * 1664525u + 1013904223u;
            s = ((v.rng >> 9) / 4194304.0f - 1.0f);
            break;
        }
        case Bell: {  // simple FM bell
            v.phase2 += freq * 3.5 / kRate;
            if (v.phase2 >= 1) v.phase2 -= 1;
            float mod = std::sin(2 * kPi * (float)v.phase2) * 2.0f * Env(d, v.t);
            s = std::sin(2 * kPi * (float)v.phase + mod);
            break;
        }
        case Click: {
            v.rng = v.rng * 1664525u + 1013904223u;
            s = ((v.rng >> 9) / 4194304.0f - 1.0f);
            break;
        }
    }
    if (d.freq2 > 0 && d.wave == Sine) {  // two-note cues: second half at freq2
        // handled by caller via freq switch
    }
    return s;
}

void Callback(ma_device*, void* out, const void*, ma_uint32 frames) {
    auto* o = static_cast<float*>(out);
    std::fill(o, o + frames * 2, 0.f);
    std::unique_lock lk(mu, std::try_to_lock);
    if (!lk.owns_lock() || silenced) return;
    float mv = master;
    DWORD now = GetTickCount();
    for (auto& v : voices) {
        if (!v.active || !v.def) continue;
        const CueDef& d = *v.def;
        // repeating voice that is no longer updated: finish
        bool repeating = !v.id.empty() && v.intervalS > 0;
        if (repeating && now - v.lastUpdate > 600) repeating = false, v.intervalS = 0;
        // spatial parameters (listener frame)
        float dist = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
        float az = std::atan2(v.x, v.y);  // 0 ahead, +pi/2 right
        float pan = std::sin(az);
        bool behind = v.y < -0.5f && dist > 0.5f;
        float fam = 1.f;
        auto fit = familyVol.find(d.family);
        if (fit != familyVol.end()) fam = fit->second;
        float distGain = dist < 2 ? 1.f : std::max(0.25f, 1.f - (dist - 2) / 120.f);
        float g = d.gain * v.gain * distGain * fam * mv * (behind ? 0.75f : 1.f);
        float tl = g * std::cos((pan + 1) * kPi / 4), tr = g * std::sin((pan + 1) * kPi / 4);
        float pitch = std::pow(2.f, std::clamp(v.z / 5.f, -1.f, 1.f) * 4.f / 12.f);  // +-4 semitones per 5 m
        float lpAlpha = behind ? 0.12f : 1.f;
        double total = (d.durMs + d.releaseMs * 1.5) / 1000.0;
        for (ma_uint32 i = 0; i < frames; ++i) {
            double f = d.freq * pitch * (1 + d.sweep * std::min(1.0, v.t / (d.durMs / 1000.0)));
            if (d.freq2 > 0 && v.t > d.durMs / 2000.0) f = d.freq2 * pitch;
            float s = Osc(v, d, f) * Env(d, v.t);
            v.lp += lpAlpha * (s - v.lp);
            s = v.lp;
            v.curL += (tl - v.curL) * 0.002f;  // ~10 ms smoothing
            v.curR += (tr - v.curR) * 0.002f;
            o[i * 2] += s * v.curL;
            o[i * 2 + 1] += s * v.curR;
            v.t += 1.0 / kRate;
            v.sinceNote += 1.0 / kRate;
            if (v.t > total) {
                if (repeating && v.sinceNote >= v.intervalS) {
                    v.t = 0;
                    v.sinceNote = 0;
                } else if (!repeating && v.t > total) {
                    v.active = false;
                    break;
                }
            }
        }
    }
    for (ma_uint32 i = 0; i < frames * 2; ++i) o[i] = std::tanh(o[i]);  // soft limit
}

VoiceState* Alloc() {
    for (auto& v : voices)
        if (!v.active) return &v;
    return nullptr;
}
}  // namespace

void Init() {
    if (ready) return;
    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format = ma_format_f32;
    cfg.playback.channels = 2;
    cfg.sampleRate = kRate;
    cfg.periodSizeInMilliseconds = 10;
    cfg.dataCallback = Callback;
    if (ma_device_init(nullptr, &cfg, &device) != MA_SUCCESS) {
        LOG("audio: device init failed");
        return;
    }
    if (ma_device_start(&device) != MA_SUCCESS) {
        LOG("audio: device start failed");
        ma_device_uninit(&device);
        return;
    }
    ready = true;
    LOG("audio: started on %s", device.playback.name);
}

void Shutdown() {
    if (!ready.exchange(false)) return;
    ma_device_uninit(&device);
}

bool Ready() { return ready; }

void Play(const std::string& cue, float x, float y, float z, float gain) {
    const CueDef* d = Find(cue);
    if (!d || !ready) return;
    std::lock_guard lk(mu);
    VoiceState* v = Alloc();
    if (!v) return;
    *v = VoiceState{};
    v->active = true;
    v->def = d;
    v->x = x, v->y = y, v->z = z, v->gain = gain;
    v->rng = (uint32_t)GetTickCount() * 2654435761u;
}

void Voice(const std::string& id, const std::string& cue, float x, float y, float z, float intervalMs, float gain) {
    const CueDef* d = Find(cue);
    if (!d || !ready) return;
    std::lock_guard lk(mu);
    VoiceState* hit = nullptr;
    for (auto& v : voices)
        if (v.active && v.id == id) hit = &v;
    if (!hit) {
        hit = Alloc();
        if (!hit) return;
        *hit = VoiceState{};
        hit->active = true;
        hit->id = id;
        hit->sinceNote = 1e9;
    }
    hit->def = d;
    hit->x = x, hit->y = y, hit->z = z, hit->gain = gain;
    hit->intervalS = std::max(0.05f, intervalMs / 1000.f);
    hit->lastUpdate = GetTickCount();
}

void StopVoice(const std::string& id) {
    std::lock_guard lk(mu);
    for (auto& v : voices)
        if (v.active && v.id == id) v.intervalS = 0, v.lastUpdate = 0;
}

void StopAll() {
    std::lock_guard lk(mu);
    for (auto& v : voices) v.active = false;
}

void SetMaster(float v) { master = v; }
void SetFamily(const std::string& f, float v) {
    std::lock_guard lk(mu);
    familyVol[f] = v;
}
void SetSilenced(bool on) { silenced = on; }
bool Silenced() { return silenced; }
bool HasCue(const std::string& cue) { return Find(cue) != nullptr; }
std::string CueList() {
    std::string s;
    for (auto& c : kCues) s += (s.empty() ? "" : ",") + c.name;
    return s;
}

}  // namespace dbha::audio
