// kz_params.h - Kilnz's parameter list. ORDER AND IDS ARE PERMANENT once released; append only.
// SPDX-License-Identifier: MIT
#ifndef KZ_PARAMS_H
#define KZ_PARAMS_H
namespace kz {
enum P {
    kVolume, kDrive, kCircuit, kLevel, kMix, kFreq, kReso, kType, kFilterOn, kEqLo, kEqHi, kActive,
    kEnvAmt, kLfoAmt, kFreqPan, kDirt, kGateThr, kGateHold, kGateRel, kGateRange, kFlow, kFxOn, kQuality,
    kBitsOn, kBitsRate, kBitsDepth, kBitsFilter, kBitsMix,
    kWarbOn, kWarbDepth, kWarbSpeed, kWarbBase, kWarbWidth, kWarbNoise, kWarbHpf, kWarbStereo, kWarbMix,
    kCompOn, kCompThr, kCompAtk, kCompRel, kCompGain, kCompRatio, kCompSc, kCompMix,
    kBassMode, kBassXover, kBassLo, kBassHi,
    kChoOn, kChoDepth, kChoSpeed, kChoWidth, kChoMix,
    kDelOn, kDelTime, kDelPing, kDelWidth, kDelFeed, kDelHpf, kDelLpf, kDelMix,
    kRevOn, kRevPre, kRevDecay, kRevFreq, kRevGain, kRevHpf, kRevLpf, kRevMix,
    kEnvMode, kEnvAtk, kEnvRel, kEnvTrig, kEnvBase, kEnvWidth, kEnvDest1, kEnvDep1, kEnvDest2, kEnvDep2,
    kL1Speed, kL1Mult, kL1Wave, kL1Start, kL1Fade, kL1Mode, kL1Dest1, kL1Dep1, kL1Dest2, kL1Dep2,
    kL2Speed, kL2Mult, kL2Wave, kL2Start, kL2Fade, kL2Mode, kL2Dest1, kL2Dep1, kL2Dest2, kL2Dep2,
    kBStarve, kBLeak, kBHum, kBJoint, kBSample, kBHeat, kBDiode, kBend,
    kCount
};
enum Block { BBits, BHeat, BWarb, BComp, BBass, BCho, BDel, BRev, kBlocks };
constexpr int kFlows = 10, kCircuits = 8, kTypes = 7, kDests = 17, kTimes = 19, kMults = 24;
constexpr int kOrder[kFlows][kBlocks] = {
    {BBits, BHeat, BWarb, BComp, BBass, BCho, BDel, BRev},   // Factory
    {BHeat, BBits, BWarb, BComp, BBass, BCho, BDel, BRev},   // Heat First
    {BComp, BBits, BHeat, BWarb, BBass, BCho, BDel, BRev},   // Squash In
    {BBits, BHeat, BWarb, BBass, BCho, BDel, BRev, BComp},   // Glue Last
    {BCho, BDel, BRev, BBits, BHeat, BWarb, BComp, BBass},   // Burnt Space
    {BBits, BDel, BHeat, BWarb, BComp, BBass, BCho, BRev},   // Echo Drive
    {BBits, BWarb, BComp, BCho, BDel, BRev, BHeat, BBass},   // Heat Last
    {BWarb, BHeat, BDel, BComp, BBass, BCho, BRev, BBits},   // Tape Deck
    {BHeat, BWarb, BComp, BBass, BCho, BDel, BRev, BBits},   // Lo-Fi Last
    {BBass, BBits, BHeat, BWarb, BComp, BCho, BDel, BRev},   // Low Split
};
constexpr const char* kFlowName[kFlows] = {"Factory", "Heat First", "Squash In", "Glue Last", "Burnt Space", "Echo Drive", "Heat Last", "Tape Deck", "LoFi Last", "Low First"};
constexpr const char* kCircuitName[kCircuits] = {"Clean", "Saturate", "Glow", "Mid Push", "Crunch", "Distortion", "Fuzz", "High Gain"};
constexpr float kTime128[kTimes] = {1, 2, 2.6667f, 3, 4, 5.3333f, 6, 8, 10.6667f, 12, 16, 21.3333f, 24, 32, 42.6667f, 48, 64, 96, 128};
}  // namespace kz
#endif
