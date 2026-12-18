// Stadiumz.cpp - an '80s belt-clip headphone amp (sustain compressor, LED distortion, speaker filter, doubler and
// chamber echo), for standalone MPCs.
//
// SPDX-License-Identifier: MIT
//
// DSP in src/stad_engine.h, parameters in src/stad_params.h, defaults and programs in src/stad_map.h.
// No host calls and no threads. prepare()/reset() only raise a flag; the engine's buffers are made in the constructor.

#include "mpc_plugin.h"
#include "gc_preset_report.h"
#include "stad_engine.h"
#include "stad_map.h"
#include "stad_params.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace stz;

class Stadiumz : public mpc::Plugin
{
public:
    Stadiumz() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        auto pct = [&](const char* id, const char* name, int idx) { addParam(floatParam(id, name, 0.0f, 100.0f, kDef[idx], "%", 0)); };
        addParam(floatParam("level", "Level", -24.0f, 12.0f, kDef[kLevel], "dB", 1));
        addParam(choiceParam("effects", "Effects", { "Echo Off", "Normal", "Chorus Off", "Dry" }, (int)kDef[kEffects]));
        addParam(choiceParam("mode", "Mode", { "Dist", "Edge", "Cln 1", "Cln 2" }, (int)kDef[kMode]));
        addParam(floatParam("input", "Input", -12.0f, 24.0f, kDef[kInput], "dB", 1));
        pct("sustain", "Sustain", kSustain);
        pct("treble", "Treble", kTreble);
        pct("cab", "Cab", kCab);
        pct("gate", "Gate", kGate);
        addParam(floatParam("rate", "Rate", 0.1f, 6.0f, kDef[kRate], "Hz", 2));
        pct("depth", "Depth", kDepth);
        addParam(floatParam("delay", "Delay", 5.0f, 30.0f, kDef[kDelay], "ms", 1));
        pct("width", "Width", kWidth);
        pct("echo", "Echo", kEcho);
        addParam(floatParam("time", "Time", 50.0f, 200.0f, kDef[kTime], "%", 0));
        pct("regen", "Regen", kRegen);
        pct("mix", "Mix", kMix);
        pct("b_clock", "Clock", kBClock);
        pct("b_starve", "Starve", kBStarve);
        pct("b_pump", "Pump", kBPump);
        pct("b_howl", "Howl", kBHowl);
        pct("b_fold", "Fold", kBFold);
        pct("b_warble", "Warble", kBWarble);
        addParam(choiceParam("b_voice", "Voice", { "LED", "Diode", "Fuzz" }, 0));
        addParam(boolParam("b_bend", "Bend", false));
        if (numParams() != kNumParams) mpc::log("Stadiumz: parameter count mismatch");
        addPrograms();
    }

    void prepare(double sampleRate, int) override
    {
        pendingFs_.store(sampleRate > 1000.0 ? sampleRate : 48000.0, std::memory_order_release);
        resetPending_.store(true, std::memory_order_release);
    }
    void reset() override { resetPending_.store(true, std::memory_order_release); }

    void process(mpc::ProcessContext& ctx) override
    {
        const double newFs = pendingFs_.exchange(0.0, std::memory_order_acq_rel);
        if (newFs > 0.0) { engine_.prepare((float)newFs); resetPending_.store(true); }
        float v[kNumParams];
        for (int i = 0; i < kNumParams; ++i) v[i] = param(i).toPlain(getNormalised(i));
        engine_.set(toSettings(v));
        if (resetPending_.exchange(false, std::memory_order_acq_rel)) engine_.reset();
        const float* inL = ctx.inputs[0];
        const float* inR = ctx.numInputs > 1 ? ctx.inputs[1] : ctx.inputs[0];
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : ctx.outputs[0];
        engine_.process(inL, inR, outL, outR, ctx.numFrames);
    }

    bool formatValue(int index, float v, std::string& out) override
    {
        char buf[40];
        switch (index)
        {
            case kLevel: case kInput:
                std::snprintf(buf, sizeof buf, "%+.1f dB", (double)v); out = buf; return true;
            case kSustain:
                std::snprintf(buf, sizeof buf, "%.0f x", (double)std::pow(10.0f, (12.0f + 0.34f * v) / 20.0f)); out = buf; return true;
            case kCab:
                std::snprintf(buf, sizeof buf, "%.1f kHz", 2.5 * std::pow(6.5 / 2.5, (double)v / 100.0)); out = buf; return true;
            case kGate:
                if (v < 0.5f) { out = "Off"; return true; }
                std::snprintf(buf, sizeof buf, "%.0f dB", -90.0 + 0.5 * (double)v); out = buf; return true;
            case kRate:
                std::snprintf(buf, sizeof buf, "%.2f Hz", (double)v); out = buf; return true;
            case kDepth:
                std::snprintf(buf, sizeof buf, "%.1f ms", 3.2 * (double)v / 100.0); out = buf; return true;
            case kDelay:
                std::snprintf(buf, sizeof buf, "%.1f ms", (double)v); out = buf; return true;
            case kTime:
                std::snprintf(buf, sizeof buf, "%.0f ms", 90.0 * (double)v / 100.0); out = buf; return true;
            case kBClock: case kBStarve: case kBPump: case kBHowl: case kBFold: case kBWarble:
                if (v < 0.5f) { out = "Off"; return true; }
                std::snprintf(buf, sizeof buf, "%d %%", (int)std::lround(v)); out = buf; return true;
            case kTreble: case kWidth: case kEcho: case kRegen: case kMix:
                std::snprintf(buf, sizeof buf, "%d %%", (int)std::lround(v)); out = buf; return true;
            default: break;
        }
        return false;
    }

private:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Stadiumz";
        i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('S', 't', 'd', 'z');
        i.version = 100;
        i.isInstrument = false;
        i.numInputs = 2;
        i.numOutputs = 2;
        i.sendsMidi = false;
        i.wantsMidi = false;
        i.tailSamples = 0;
        return i;
    }

    void addPrograms()
    {
        for (const ProgDef& pd : programs())
        {
            std::vector<float> v((size_t)numParams());
            for (int i = 0; i < numParams(); ++i) v[(size_t)i] = param(i).def;
            for (const KV& x : pd.kv) v[(size_t)x.p] = x.v;
            addProgram(pd.name, v);
        }
    }

    stz::Engine engine_;
    std::atomic<double> pendingFs_{ 0.0 };
    std::atomic<bool> resetPending_{ true };
};

GC_PLUGIN_ENTRY(Stadiumz)
