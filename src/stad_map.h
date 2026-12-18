// stad_map.h - defaults, settings map, factory programs.
//
// SPDX-License-Identifier: MIT

#pragma once

#include "stad_engine.h"
#include "stad_params.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace stz {

// Defaults: the box as it left the factory. Normal effects, Dist, the patent's compressor gain, the 4 kHz corner,
// the doubler at 20 ms +-1.6 ms and 1.7 Hz, the offset stereo mix at full width.
constexpr float kDef[kNumParams] = {
    0,              // Level dB
    kNormal,        // Effects
    kDist,          // Mode
    0,              // Input dB
    51, 50, 50, 20, // Sustain, Treble, Cab, Gate (%)
    1.7f, 50, 20, 100,  // Rate Hz, Depth %, Delay ms, Width %
    50, 100, 40, 100,   // Echo %, Time %, Regen %, Mix %
    0, 0, 0, 0, 0, 0, 0, 0
};

inline Settings toSettings(const float* v)
{
    auto pc = [&](int k) { return std::clamp(v[k] / 100.0f, 0.0f, 1.0f); };
    auto i = [&](int k) { return (int)std::lround(v[k]); };
    Settings s;
    s.levelDb = v[kLevel];
    s.fx = std::clamp(i(kEffects), 0, 3);
    s.mode = std::clamp(i(kMode), 0, 3);
    s.inputDb = v[kInput];
    s.sustain = pc(kSustain); s.treble = pc(kTreble); s.cab = pc(kCab); s.gate = pc(kGate);
    s.rateHz = v[kRate]; s.depth = pc(kDepth); s.delayMs = v[kDelay]; s.width = pc(kWidth);
    s.echo = pc(kEcho); s.time = std::clamp(v[kTime] / 100.0f, 0.5f, 2.0f); s.regen = pc(kRegen); s.mix = pc(kMix);
    s.bend = v[kBend] >= 0.5f;
    s.bClock = pc(kBClock); s.bStarve = pc(kBStarve); s.bPump = pc(kBPump); s.bHowl = pc(kBHowl);
    s.bFold = pc(kBFold); s.bWarble = pc(kBWarble); s.bVoice = std::clamp(i(kBVoice), 0, 2);
    return s;
}

struct KV { int p; float v; };
struct ProgDef { const char* name; std::initializer_list<KV> kv; };

inline const std::initializer_list<ProgDef>& programs()
{
    static const std::initializer_list<ProgDef> p = {
        { "Init", {} },
        { "Arena Lead", { { kMode, kDist }, { kSustain, 62 }, { kEcho, 60 }, { kRegen, 50 } } },
        { "Feeling Clean", { { kMode, kCln2 }, { kEffects, kNormal }, { kSustain, 55 }, { kEcho, 45 } } },
        { "Edge Rhythm", { { kMode, kEdge }, { kEffects, kChorusOff }, { kEcho, 30 }, { kWidth, 70 } } },
        { "Clean Sparkle", { { kMode, kCln1 }, { kDepth, 60 }, { kEcho, 40 } } },
        { "Studio Clean 2", { { kMode, kCln2 }, { kEffects, kEchoOff }, { kWidth, 80 } } },
        { "Tuning Position", { { kMode, kDist }, { kEffects, kChorusOff }, { kEcho, 35 } } },
        { "Dry Sustainer", { { kMode, kDist }, { kEffects, kDry }, { kSustain, 70 } } },
        { "Long Chorus", { { kMode, kCln2 }, { kRate, 0.6f }, { kDepth, 85 }, { kDelay, 26 }, { kEcho, 35 } } },
        { "Big Chamber", { { kMode, kDist }, { kEcho, 85 }, { kTime, 160 }, { kRegen, 65 } } },
        { "Keys Wash", { { kMode, kCln2 }, { kSustain, 35 }, { kDepth, 70 }, { kEcho, 60 }, { kTime, 130 } } },
        { "Drum Crunch", { { kMode, kEdge }, { kEffects, kDry }, { kMix, 55 }, { kSustain, 40 }, { kWidth, 0 } } },
        { "Dark Cab Lead", { { kMode, kDist }, { kCab, 25 }, { kTreble, 70 }, { kEcho, 55 } } },
        { "Mono Bedroom", { { kMode, kDist }, { kWidth, 0 }, { kEcho, 35 } } },
        { "Bent: Dying Batteries", { { kBend, 1 }, { kBStarve, 70 }, { kMode, kDist }, { kEcho, 40 } } },
        { "Bent: Slow Clock", { { kBend, 1 }, { kBClock, 65 }, { kMode, kCln2 }, { kEcho, 70 } } },
        { "Bent: Breather", { { kBend, 1 }, { kBPump, 75 }, { kMode, kEdge }, { kSustain, 80 }, { kLevel, -6 } } },
        { "Bent: Runaway Room", { { kBend, 1 }, { kBHowl, 55 }, { kMode, kCln1 }, { kEcho, 70 }, { kRegen, 70 } } },
        { "Bent: Folded Diodes", { { kBend, 1 }, { kBFold, 60 }, { kBVoice, kDiode }, { kMode, kDist } } },
    };
    return p;
}

}  // namespace stz
