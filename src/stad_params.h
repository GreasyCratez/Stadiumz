// stad_params.h - Stadiumz parameter list.
//
// SPDX-License-Identifier: MIT
//
// PARAMETER ORDER IS FROZEN once released. Only ever append.
// Parameter 0 is the output Level. The host may nudge it; a nudge only changes level.

#pragma once

namespace stz {

enum P
{
    kLevel,                                 // output level, dB
    // --- the box's own panel: the effects switch, the mode switch, (the input jack) ----------------------------------
    kEffects,                               // Echo Off / Normal / Chorus Off / Dry (Dry is ours: the reissue's bypass)
    kMode,                                  // Dist / Edge / Cln 1 / Cln 2
    kInput,                                 // dB into the compressor (the reissue's input slider)
    // --- ours: the amp -----------------------------------------------------------------------------------------------
    kSustain,                               // compressor idle gain
    kTreble,                                // the low-level treble boost in front of the distortion (12A)
    kCab,                                   // complex filter top corner
    kGate,                                  // noise gate in front of the compressor
    // --- ours: the doubler -------------------------------------------------------------------------------------------
    kRate, kDepth, kDelay, kWidth,
    // --- ours: the chamber echo --------------------------------------------------------------------------------------
    kEcho, kTime, kRegen, kMix,
    // --- BENT --------------------------------------------------------------------------------------------------------
    kBClock, kBStarve, kBPump, kBHowl, kBFold, kBWarble, kBVoice, kBend,
    kNumParams
};

}  // namespace stz
