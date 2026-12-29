// kz_programs.h - factory programs: only what differs from the defaults. SPDX-License-Identifier: MIT
#ifndef KZ_PROGRAMS_H
#define KZ_PROGRAMS_H
#include <vector>
#include "kz_params.h"
namespace kz {
struct Set { int p; float v; };
struct Program { const char* name; const Set* sets; int n; };
constexpr Set kP0[] = {{kCircuit, 1.0f}, {kDrive, 56.0f}, {kLevel, 100.0f}};
constexpr Set kP1[] = {{kCircuit, 1.0f}, {kDrive, 44.0f}, {kLevel, 92.0f}, {kCompOn, 1.0f}, {kCompThr, -14.0f}, {kCompAtk, 70.0f}, {kCompRel, 50.0f}, {kCompGain, 1.0f}, {kCompRatio, 2.0f}, {kCompSc, 20.0f}, {kEqLo, 8.0f}};
constexpr Set kP2[] = {{kCircuit, 2.0f}, {kDrive, 52.0f}, {kLevel, 100.0f}, {kEqLo, 20.0f}, {kType, 0.0f}, {kFreq, 108.0f}, {kReso, 30.0f}};
constexpr Set kP3[] = {{kCircuit, 3.0f}, {kDrive, 48.0f}, {kLevel, 90.0f}, {kEqHi, 14.0f}, {kType, 4.0f}, {kFreq, 24.0f}, {kCompOn, 1.0f}, {kCompThr, -14.0f}, {kCompAtk, 80.0f}, {kCompRel, 40.0f}, {kCompGain, 1.0f}};
constexpr Set kP4[] = {{kCircuit, 0.0f}, {kDrive, 40.0f}, {kLevel, 100.0f}, {kType, 4.0f}, {kFreq, 30.0f}, {kEqHi, 18.0f}};
constexpr Set kP5[] = {{kCircuit, 4.0f}, {kDrive, 54.0f}, {kLevel, 100.0f}, {kEqLo, 10.0f}, {kEqHi, 6.0f}};
constexpr Set kP6[] = {{kCircuit, 1.0f}, {kDrive, 56.0f}, {kLevel, 100.0f}, {kMix, 50.0f}, {kCompOn, 1.0f}, {kCompThr, -16.0f}, {kCompAtk, 40.0f}, {kCompRel, 40.0f}, {kCompGain, 1.0f}, {kCompRatio, 6.0f}, {kCompMix, 90.0f}};
constexpr Set kP7[] = {{kCircuit, 2.0f}, {kDrive, 40.0f}, {kLevel, 93.0f}, {kEqLo, 12.0f}, {kBassMode, 2.0f}, {kBassXover, 50.0f}, {kBassHi, 127.0f}};
constexpr Set kP8[] = {{kCircuit, 3.0f}, {kDrive, 66.0f}, {kLevel, 101.0f}, {kType, 0.0f}, {kFreq, 92.0f}, {kReso, 45.0f}, {kEnvAmt, 18.0f}, {kEnvMode, 2.0f}, {kMix, 100.0f}};
constexpr Set kP9[] = {{kCircuit, 5.0f}, {kDrive, 76.0f}, {kLevel, 100.0f}, {kMix, 80.0f}, {kBassMode, 2.0f}, {kBassXover, 58.0f}, {kEqLo, 6.0f}, {kFreq, 104.0f}};
constexpr Set kP10[] = {{kCircuit, 2.0f}, {kDrive, 36.0f}, {kLevel, 100.0f}, {kChoOn, 1.0f}, {kChoDepth, 40.0f}, {kChoSpeed, 36.0f}, {kChoMix, 54.0f}, {kEqHi, 8.0f}};
constexpr Set kP11[] = {{kCircuit, 3.0f}, {kDrive, 56.0f}, {kLevel, 96.0f}, {kType, 0.0f}, {kFreq, 100.0f}, {kRevOn, 1.0f}, {kRevDecay, 44.0f}, {kRevMix, 22.0f}};
constexpr Set kP12[] = {{kCircuit, 5.0f}, {kDrive, 62.0f}, {kLevel, 115.0f}, {kDelOn, 1.0f}, {kDelTime, 11.0f}, {kDelPing, 1.0f}, {kDelWidth, 50.0f}, {kDelFeed, 52.0f}, {kDelMix, 32.0f}, {kFreq, 110.0f}, {kReso, 24.0f}};
constexpr Set kP13[] = {{kCircuit, 1.0f}, {kDrive, 36.0f}, {kLevel, 100.0f}, {kRevOn, 1.0f}, {kRevDecay, 80.0f}, {kRevMix, 45.0f}, {kChoOn, 1.0f}, {kChoMix, 56.0f}, {kType, 0.0f}, {kFreq, 104.0f}};
constexpr Set kP14[] = {{kCircuit, 0.0f}, {kDrive, 30.0f}, {kLevel, 90.0f}, {kEqLo, 7.0f}, {kEqHi, 9.0f}, {kCompOn, 1.0f}, {kCompThr, -14.0f}, {kCompAtk, 90.0f}, {kCompRel, 60.0f}, {kCompGain, 0.0f}, {kCompRatio, 0.0f}, {kCompSc, 24.0f}};
constexpr Set kP15[] = {{kCircuit, 1.0f}, {kDrive, 62.0f}, {kLevel, 100.0f}, {kType, 1.0f}, {kFreq, 116.0f}, {kWarbOn, 1.0f}, {kWarbDepth, 18.0f}, {kWarbSpeed, 30.0f}, {kWarbNoise, 14.0f}};
constexpr Set kP16[] = {{kCircuit, 1.0f}, {kDrive, 70.0f}, {kLevel, 100.0f}, {kWarbOn, 1.0f}, {kWarbDepth, 52.0f}, {kWarbSpeed, 0.0f}, {kWarbNoise, 40.0f}, {kWarbBase, 20.0f}, {kWarbWidth, 92.0f}, {kFlow, 7.0f}};
constexpr Set kP17[] = {{kCircuit, 0.0f}, {kDrive, 44.0f}, {kLevel, 100.0f}, {kBitsOn, 1.0f}, {kBitsDepth, 12.0f}, {kBitsRate, 38.0f}, {kBitsFilter, -12.0f}};
constexpr Set kP18[] = {{kCircuit, 4.0f}, {kDrive, 50.0f}, {kLevel, 100.0f}, {kBitsOn, 1.0f}, {kBitsDepth, 8.0f}, {kBitsRate, 52.0f}, {kBitsFilter, -18.0f}, {kWarbOn, 1.0f}, {kWarbDepth, 30.0f}, {kFlow, 8.0f}};
constexpr Set kP19[] = {{kCircuit, 3.0f}, {kDrive, 58.0f}, {kLevel, 105.0f}, {kType, 0.0f}, {kFreq, 64.0f}, {kReso, 62.0f}, {kL1Dest1, 1.0f}, {kL1Dep1, 40.0f}, {kL1Speed, 32.0f}, {kL1Mult, 3.0f}, {kL1Wave, 1.0f}};
constexpr Set kP20[] = {{kCircuit, 2.0f}, {kDrive, 50.0f}, {kLevel, 100.0f}, {kType, 0.0f}, {kFreq, 70.0f}, {kReso, 40.0f}, {kL1Wave, 3.0f}, {kL1Speed, 32.0f}, {kL1Mult, 4.0f}, {kL1Dest1, 1.0f}, {kL1Dep1, -44.0f}};
constexpr Set kP21[] = {{kCircuit, 4.0f}, {kDrive, 48.0f}, {kLevel, 115.0f}, {kType, 0.0f}, {kFreq, 56.0f}, {kReso, 72.0f}, {kEnvAmt, 44.0f}, {kEnvMode, 2.0f}, {kEnvAtk, 16.0f}, {kEnvRel, 52.0f}};
constexpr Set kP22[] = {{kCircuit, 1.0f}, {kDrive, 50.0f}, {kLevel, 100.0f}, {kType, 0.0f}, {kFreq, 78.0f}, {kReso, 55.0f}, {kFreqPan, 20.0f}, {kL1Dest1, 8.0f}, {kL1Dep1, 36.0f}, {kL1Speed, 16.0f}, {kL1Mult, 2.0f}};
constexpr Set kP23[] = {{kCircuit, 5.0f}, {kDrive, 60.0f}, {kLevel, 104.0f}, {kType, 2.0f}, {kFreq, 78.0f}, {kReso, 40.0f}, {kEqLo, -14.0f}};
constexpr Set kP24[] = {{kCircuit, 6.0f}, {kDrive, 76.0f}, {kLevel, 100.0f}, {kType, 0.0f}, {kFreq, 100.0f}, {kRevOn, 1.0f}, {kRevDecay, 56.0f}, {kRevMix, 24.0f}};
constexpr Set kP25[] = {{kCircuit, 6.0f}, {kDrive, 92.0f}, {kLevel, 100.0f}, {kGateThr, 62.0f}, {kGateHold, 6.0f}, {kGateRel, 14.0f}, {kFreq, 104.0f}};
constexpr Set kP26[] = {{kCircuit, 1.0f}, {kDrive, 52.0f}, {kLevel, 100.0f}, {kDelOn, 1.0f}, {kDelTime, 12.0f}, {kDelPing, 1.0f}, {kDelFeed, 78.0f}, {kDelHpf, 44.0f}, {kDelLpf, 78.0f}, {kDelMix, 46.0f}, {kRevOn, 1.0f}, {kRevMix, 20.0f}, {kDelWidth, 63.0f}, {kFlow, 0.0f}};
constexpr Set kP27[] = {{kCircuit, 2.0f}, {kDrive, 56.0f}, {kLevel, 90.0f}, {kRevOn, 1.0f}, {kRevDecay, 64.0f}, {kRevMix, 40.0f}, {kFlow, 4.0f}};
constexpr Set kP28[] = {{kCircuit, 4.0f}, {kDrive, 52.0f}, {kLevel, 100.0f}, {kDelOn, 1.0f}, {kDelTime, 9.0f}, {kDelFeed, 60.0f}, {kDelMix, 28.0f}, {kFlow, 5.0f}};
constexpr Set kP29[] = {{kCircuit, 0.0f}, {kDrive, 58.0f}, {kLevel, 100.0f}, {kDirt, 64.0f}, {kType, 0.0f}, {kFreq, 96.0f}, {kReso, 36.0f}};
constexpr Set kP30[] = {{kCircuit, 1.0f}, {kDrive, 52.0f}, {kLevel, 100.0f}, {kType, 5.0f}, {kFreq, 76.0f}, {kReso, 48.0f}, {kL1Dest1, 1.0f}, {kL1Dep1, 30.0f}, {kL1Speed, 8.0f}, {kL1Mult, 2.0f}, {kL2Dest1, 8.0f}, {kL2Dep1, 20.0f}, {kL2Speed, 12.0f}, {kL2Mult, 2.0f}, {kL1Dest2, 2.0f}, {kL1Dep2, 24.0f}, {kL2Dest2, 6.0f}, {kL2Dep2, 28.0f}};
constexpr Set kP31[] = {{kCircuit, 3.0f}, {kDrive, 46.0f}, {kLevel, 76.0f}, {kType, 6.0f}, {kFreq, 76.0f}, {kReso, 36.0f}, {kEnvDest1, 1.0f}, {kEnvDep1, 30.0f}, {kEnvMode, 1.0f}, {kEnvRel, 56.0f}, {kEnvDest2, 2.0f}, {kEnvDep2, -18.0f}};
constexpr Set kP32[] = {{kCircuit, 1.0f}, {kDrive, 54.0f}, {kLevel, 78.0f}, {kBend, 1.0f}, {kBStarve, 0.45f}, {kBHum, 0.25f}};
constexpr Set kP33[] = {{kCircuit, 2.0f}, {kDrive, 46.0f}, {kLevel, 100.0f}, {kBend, 1.0f}, {kBLeak, 0.55f}, {kBHeat, 0.3f}, {kFreq, 98.0f}, {kReso, 30.0f}};
constexpr Set kP34[] = {{kCircuit, 4.0f}, {kDrive, 56.0f}, {kLevel, 127.0f}, {kBend, 1.0f}, {kBJoint, 0.3f}, {kBHum, 0.3f}, {kBDiode, 1.0f}};
constexpr Set kP35[] = {{kCircuit, 3.0f}, {kDrive, 52.0f}, {kLevel, 100.0f}, {kBend, 1.0f}, {kBSample, 0.55f}, {kBDiode, 2.0f}, {kBHeat, 0.4f}};
const Program kPrograms[] = {
    {"Init", kP0, 3},
    {"Drum Glue", kP1, 11},
    {"Kick Weight", kP2, 7},
    {"Snare Crack", kP3, 11},
    {"Hat Polish", kP4, 6},
    {"Break Crunch", kP5, 5},
    {"Parallel Smash", kP6, 11},
    {"Bass Warm", kP7, 7},
    {"Bass Growl", kP8, 9},
    {"Sub Keeper", kP9, 8},
    {"Keys Glow", kP10, 8},
    {"Tine Barker", kP11, 8},
    {"Lead Sizzle", kP12, 11},
    {"Pad Bloom", kP13, 10},
    {"Mix Polish", kP14, 12},
    {"Tape Mix", kP15, 9},
    {"Old Cassette", kP16, 10},
    {"Twelve Bit", kP17, 7},
    {"Crushed Tape", kP18, 10},
    {"Tempo Wobble", kP19, 11},
    {"Pumping Sweep", kP20, 11},
    {"Envelope Quack", kP21, 10},
    {"Stereo Split", kP22, 11},
    {"Phone Call", kP23, 7},
    {"Fuzz Wall", kP24, 8},
    {"Gated Fuzz", kP25, 7},
    {"Dub Throw", kP26, 14},
    {"Burnt Room", kP27, 7},
    {"Echo Oven", kP28, 8},
    {"Dirt Road", kP29, 7},
    {"Notch Drift", kP30, 18},
    {"Peak Hunter", kP31, 12},
    {"Bent: Tired Cells", kP32, 6},
    {"Bent: Feedback Loaf", kP33, 8},
    {"Bent: Loose Wire", kP34, 7},
    {"Bent: Lost Clock", kP35, 7},
};
inline std::vector<float> programValues(const Program& p, std::vector<float> v) {
    for (int i = 0; i < p.n; ++i) v[size_t(p.sets[i].p)] = p.sets[i].v;
    return v;
}
}  // namespace kz
#endif
