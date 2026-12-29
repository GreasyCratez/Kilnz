// kz_engine.h - Kilnz's signal path.
//
//   in -> [ the blocks of the chosen Flow order, Heat among them ] -> Volume -> out          Active off = the input as it came
//
// Parameters are read once a host block; every 32 samples (counted across blocks, so the block size cannot change the
// sound) the envelope and the two LFOs are turned into modulation, added to the knobs, and the blocks are set up again.
// A change of Flow order dips the chain to the input, swaps, and comes back. A block that is off costs nothing.
// SPDX-License-Identifier: MIT
#ifndef KZ_ENGINE_H
#define KZ_ENGINE_H
#include "kz_fx.h"
#include "kz_heat.h"

namespace kz {

// name, parameter, how far full depth travels
struct Dest { const char* name; int p; float span, lo, hi; };
constexpr Dest kDest[kDests] = {
    {"None", -1, 0, 0, 0}, {"Frequency", kFreq, 127, 0, 127}, {"Resonance", kReso, 127, 0, 127}, {"Drive", kDrive, 127, 0, 127},
    {"Level", kLevel, 127, 0, 127}, {"Mix", kMix, 127, 0, 127}, {"EQ Low", kEqLo, 127, -64, 63}, {"Dirt", kDirt, 127, 0, 127},
    {"Freq Pan", kFreqPan, 127, -64, 63}, {"Volume", kVolume, 24, -36, 12}, {"Del Feed", kDelFeed, 127, 0, 127}, {"Del LPF", kDelLpf, 127, 0, 127},
    {"Rev Mix", kRevMix, 127, 0, 127}, {"Bits Rate", kBitsRate, 127, 0, 127}, {"Warb Depth", kWarbDepth, 127, 0, 127}, {"Chorus Mix", kChoMix, 127, 0, 127},
    {"Comp Thr", kCompThr, 60, -60, 0}};

struct Transport { bool playing = false; double ppq = 0, bpm = 120; };

struct LfoState {
    double phase = 0, age = 0;       // turns; turns since the trigger
    float out = 0, held = 0, fadeAge = 0;
    bool waiting = false, done = false;
};

class Engine {
  public:
    static constexpr int kTick = 32;

    void alloc() { warb_.alloc(); cho_.alloc(); del_.alloc(); rev_.alloc(); }
    void prepare(float sr) { sr_ = sr; heat_.prepare(sr); reset(); }
    void reset() {
        heat_.reset(); bits_.clear(); warb_.clear(); comp_.clear(); bass_.clear(); cho_.clear(); del_.clear(); rev_.clear();
        for (int b = 0; b < kBlocks; ++b) { on_[b] = 0; onT_[b] = 0; }
        count_ = 0; first_ = true; flow_ = 0; flowMix_ = 1; vol_ = 1; active_ = 1; env_ = 0; gen_ = 0; genStage_ = 0; above_ = false; follow_ = 0;
        lfo_[0] = LfoState(); lfo_[1] = LfoState(); detLp_ = detHp_ = 0; freeBeat_ = 0; rng_.s = 0x1234567u; bendRng_.s = 0x7654321u;
        leakL_ = leakR_ = 0; humPh_ = 0; drop_ = dropT_ = 1; dropN_ = 0; clock_ = 0; heldL_ = heldR_ = 0; wander_ = wanderT_ = 0; wanderN_ = 0; hot_ = 0;
    }

    // P = plain parameter values. L / R in place.
    void process(const float* P, float* L, float* R, int n, const Transport& t) {
        const double per = t.bpm / (60.0 * sr_);
        if (t.playing) freeBeat_ = t.ppq;
        int done = 0;
        while (done < n) {
            if (count_ == 0) { control(P, t, freeBeat_ + per * done); count_ = kTick; }
            const int m = std::min(count_, n - done);
            run(L + done, R + done, m);
            count_ -= m; done += m;
        }
        freeBeat_ += per * n;
        if (!(std::fabs(freeBeat_) < 1e12)) freeBeat_ = 0;
    }

    float envelope() const { return env_; }
    float lfo(int i) const { return lfo_[i].out; }
    float modded(int p) const { return m_[p]; }
    int flow() const { return flow_; }
    float compCut() const { return comp_.gr; }

  private:
    static float lfoCyclesPerBeat(float speed, int mult, float bpm) {
        const int bank = mult / 12; const float m = float(1 << (mult % 12));
        const float perBar = speed * m / 128.0f;                            // speed x multiplier = 128: one turn a bar
        return bank == 0 ? perBar / 4.0f : perBar / 4.0f * 120.0f / bpm;    // the second bank keeps to 120 BPM
    }
    static float wave(int w, float p, uint32_t cycle) {
        switch (w) {
        case 0: return p < 0.25f ? 4 * p : p < 0.75f ? 2 - 4 * p : 4 * p - 4;                 // triangle
        case 1: return sin01(p);
        case 2: return p < 0.5f ? 1.0f : -1.0f;
        case 3: return 1.0f - 2.0f * p;                                                        // saw: falling
        case 4: { const float q = 1.0f - p; return q * q * q * q; }                            // exp: one way
        case 5: return p;                                                                      // ramp: one way up
        default: { uint32_t h = cycle * 2654435761u + 0x9E3779B9u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; return float(h & 0xFFFF) / 32767.5f - 1.0f; }
        }
    }

    void modulation(const float* P, const Transport& t, double beat) {
        // the envelope: a follower behind a base / width filter, and a generator it can trigger
        const float thr = P[kEnvTrig] / 127.0f, level = std::min(1.0f, follow_ * 2.5f);
        const bool above = level > thr && level > 0.001f;
        const bool trig = above && !above_;
        above_ = above ? true : level > thr * 0.7f && above_;
        const float dt = kTick / sr_;
        const float atk = 0.001f * std::pow(4000.0f, P[kEnvAtk] / 127.0f), rel = 0.005f * std::pow(1600.0f, P[kEnvRel] / 127.0f);
        const int mode = int(P[kEnvMode] + 0.5f);
        if (trig) genStage_ = 1;
        if (mode == 0) {          // AR: rise while it is loud, fall after
            const float to = above_ ? 1.0f : 0.0f;
            gen_ += (to - gen_) * (1.0f - std::exp(-dt / ((above_ ? atk : rel) * 0.4f)));
            env_ = gen_;
        } else if (mode == 1) {   // AD: up, then straight down
            if (genStage_ == 1) { gen_ += dt / atk; if (gen_ >= 1) { gen_ = 1; genStage_ = 2; } }
            else if (genStage_ == 2) { gen_ *= std::exp(-dt / (rel * 0.3f)); if (gen_ < 0.001f) { gen_ = 0; genStage_ = 0; } }
            env_ = gen_;
        } else {                  // follow
            const float to = above_ ? level : 0.0f;
            env_ += (to - env_) * (1.0f - std::exp(-dt / ((to > env_ ? atk : rel) * 0.4f)));
        }
        if (env_ < 1e-6f) env_ = 0;

        for (int i = 0; i < 2; ++i) {
            const int o = i ? kL2Speed - kL1Speed : 0;
            LfoState& l = lfo_[i];
            const int mult = std::min(kMults - 1, std::max(0, int(P[kL1Mult + o] + 0.5f)));
            const double cpb = lfoCyclesPerBeat(P[kL1Speed + o], mult, float(t.bpm));
            const double step = cpb * t.bpm / 60.0 * dt;
            const int md = int(P[kL1Mode + o] + 0.5f);
            const float start = P[kL1Start + o] / 128.0f;
            if (trig) { l.fadeAge = 0; if (md == 1 || md >= 3) { l.phase = 0; l.age = 0; l.done = false; l.waiting = false; } }
            if (md == 0 && t.playing) l.phase = beat * cpb;          // locked to the song
            else if (!(md >= 3 && l.done)) l.phase += step;
            l.age += std::fabs(step);
            const double turns = md == 0 || md == 1 || md == 2 ? l.phase : (l.age > 1 ? 1 : l.age) * (cpb < 0 ? -1 : 1);
            double whole = std::floor(turns + start);
            float p = float(turns + start - whole);
            if (md == 3 && l.age >= 1) { l.done = true; p = 0.999f; }
            if (md == 4 && l.age >= 0.5) { l.done = true; p = float(0.5 * (cpb < 0 ? -1 : 1) + start); p -= std::floor(p); }
            float v = wave(int(P[kL1Wave + o] + 0.5f), clampf(p, 0.0f, 0.99999f), uint32_t(int64_t(whole)));
            if (md == 2) { if (trig) l.held = v; v = l.held; }
            const float fade = P[kL1Fade + o] / 64.0f;
            if (fade != 0) {
                const float len = 0.15f + (1.0f - std::fabs(fade)) * 8.0f;   // seconds
                l.fadeAge += dt;
                const float k = clampf(l.fadeAge / len, 0.0f, 1.0f);
                v *= fade > 0 ? 1.0f - k : k;
            }
            l.out = v;
        }
    }

    void add(int dest, float amount) {
        const Dest& d = kDest[std::min(kDests - 1, std::max(0, dest))];
        if (d.p < 0 || amount == 0) return;
        m_[d.p] = clampf(m_[d.p] + amount * d.span, d.lo, d.hi);
    }

    void control(const float* P, const Transport& t, double beat) {
        std::memcpy(m_, P, sizeof(float) * kCount);
        modulation(P, t, beat);
        add(int(P[kEnvDest1]), env_ * P[kEnvDep1] / 63.0f);
        add(int(P[kEnvDest2]), env_ * P[kEnvDep2] / 63.0f);
        for (int i = 0; i < 2; ++i) {
            const int o = i ? kL2Speed - kL1Speed : 0;
            add(int(P[kL1Dest1 + o]), lfo_[i].out * P[kL1Dep1 + o] / 128.0f);
            add(int(P[kL1Dest2 + o]), lfo_[i].out * P[kL1Dep2 + o] / 128.0f);
        }

        // knobs glide (about 10 ms) so that no turn or modulation step is heard as a click
        static constexpr int kGlide[] = {kLevel, kMix, kFreq, kReso, kDirt, kFreqPan, kEnvAmt, kLfoAmt, kBitsRate, kBitsDepth, kBitsFilter, kWarbBase, kWarbWidth, kWarbNoise, kWarbHpf,
                                         kWarbStereo, kBassXover, kChoSpeed, kDelFeed, kDelHpf, kDelLpf, kRevDecay, kRevFreq, kRevGain, kRevHpf, kRevLpf};
        for (int i : kGlide) {
            float& g = glide_[i];
            g = first_ ? m_[i] : g + (m_[i] - g) * 0.07f;
            if (std::fabs(m_[i] - g) < 0.01f) g = m_[i];
            m_[i] = g;
        }

        const bool bend = P[kBend] > 0.5f;
        bLeak_ = bend ? P[kBLeak] : 0; bHum_ = bend ? P[kBHum] : 0; bJoint_ = bend ? P[kBJoint] : 0; bSample_ = bend ? P[kBSample] : 0;
        const float bHeat = bend ? P[kBHeat] : 0;
        if (bHeat > 0) {                                  // overheating: bias and cutoff wander, more the longer it plays
            hot_ = std::min(1.0f, hot_ + (follow_ > 0.01f ? kTick / (sr_ * 8.0f) : -kTick / (sr_ * 8.0f)));
            hot_ = std::max(0.0f, hot_);
            if (--wanderN_ <= 0) { wanderT_ = bendRng_.next(); wanderN_ = int(sr_ / kTick * 0.3f); }
            wander_ += (wanderT_ - wander_) * 0.02f;
        } else wander_ = hot_ = 0;

        HeatSet h;
        h.circuit = std::min(kCircuits - 1, std::max(0, int(P[kCircuit] + 0.5f)));
        h.type = std::min(kTypes - 1, std::max(0, int(P[kType] + 0.5f)));
        h.os = P[kQuality] > 0.5f ? 4 : 2;
        h.drive = clampf(m_[kDrive] / 127.0f, 0, 1);
        const float lv = m_[kLevel] / 100.0f; h.level = lv * lv;
        h.mix = clampf(m_[kMix] / 127.0f, 0, 1);
        float fr = m_[kFreq] + env_ * m_[kEnvAmt] / 63.0f * 100.0f + lfo_[0].out * m_[kLfoAmt] / 63.0f * 50.0f + wander_ * bHeat * (0.3f + hot_) * 14.0f;
        fr = clampf(fr, 0.0f, 127.0f);
        const float hz = 20.0f * fexp2(fr / 127.0f * 9.9658f), pan = clampf(m_[kFreqPan] / 63.0f, -1.0f, 1.0f) * 1.5f;
        h.freqL = hz * fexp2(-pan); h.freqR = hz * fexp2(pan);   // negative pan: left higher
        h.reso = m_[kReso] / 127.0f;
        h.filterOn = P[kFilterOn] > 0.5f;
        h.eqLo = clampf(m_[kEqLo] / 63.0f, -1.0f, 1.0f); h.eqHi = clampf(m_[kEqHi] / 63.0f, -1.0f, 1.0f);
        h.dirt = clampf(m_[kDirt] / 127.0f, 0, 1);
        const float gt = P[kGateThr];
        h.gateThr = gt < 0.5f ? 0.0f : db2lin(-72.0f + gt / 127.0f * 66.0f);
        h.gateFloor = P[kGateRange] >= 126.5f ? 0.0f : db2lin(-P[kGateRange] / 127.0f * 80.0f);
        h.gateHold = P[kGateHold] / 127.0f * 1.5f;
        h.gateRel = 0.005f * std::pow(400.0f, P[kGateRel] / 127.0f);
        h.starve = bend ? P[kBStarve] : 0; h.heatBias = wander_ * bHeat * (0.4f + hot_) * 0.7f;
        h.diode = bend ? int(P[kBDiode] + 0.5f) : 0;

        FxSet s; s.p = m_; s.sr = sr_; s.bpm = float(t.bpm);
        const bool fx = P[kFxOn] > 0.5f;
        onT_[BHeat] = 1;
        onT_[BBits] = fx && P[kBitsOn] > 0.5f; onT_[BWarb] = fx && P[kWarbOn] > 0.5f; onT_[BComp] = fx && P[kCompOn] > 0.5f;
        onT_[BBass] = fx && P[kBassMode] > 0.5f; onT_[BCho] = fx && P[kChoOn] > 0.5f; onT_[BDel] = fx && P[kDelOn] > 0.5f; onT_[BRev] = fx && P[kRevOn] > 0.5f;

        const int want = std::min(kFlows - 1, std::max(0, int(P[kFlow] + 0.5f)));
        if (first_) {
            first_ = false; flow_ = want; flowMix_ = 1; active_ = P[kActive] > 0.5f ? 1.0f : 0.0f;
            for (int b = 0; b < kBlocks; ++b) on_[b] = onT_[b];
            vol_ = volume(m_[kVolume]);
        }
        if (want != flow_ && flowMix_ <= 0) { flow_ = want; }
        flowTarget_ = want != flow_ ? 0.0f : 1.0f;
        volT_ = volume(m_[kVolume]);
        activeT_ = P[kActive] > 0.5f ? 1.0f : 0.0f;

        heat_.control(h, makeup_, kTick);
        // a block that has faded out is cleared once, so it comes back clean
        for (int b = 0; b < kBlocks; ++b) if (on_[b] <= 0 && onT_[b] > 0) clearBlock(b);
        if (runs(BBits)) bits_.control(s);
        if (runs(BWarb)) warb_.control(s);
        if (runs(BComp)) comp_.control(s);
        if (runs(BBass)) bass_.control(s);
        if (runs(BCho)) cho_.control(s);
        if (runs(BDel)) del_.control(s);
        if (runs(BRev)) rev_.control(s);
        detHpA_ = onePoleG(20.0f * fexp2(P[kEnvBase] / 127.0f * 9.3f), sr_);
        detBase_ = P[kEnvBase] > 0.5f;
        detLpA_ = onePoleG(20.0f * fexp2(clampf((P[kEnvBase] + P[kEnvWidth]) / 127.0f, 0, 1) * 10.0f), sr_);
    }

    static float volume(float db) { return db <= -35.95f ? 0.0f : std::fabs(db) < 0.005f ? 1.0f : db2lin(db); }
    bool runs(int b) const { return on_[b] > 0 || onT_[b] > 0; }
    void clearBlock(int b) {
        switch (b) {
        case BBits: bits_.clear(); break; case BWarb: warb_.clear(); break; case BComp: comp_.clear(); break; case BBass: bass_.clear(); break;
        case BCho: cho_.clear(); break; case BDel: del_.clear(); break; case BRev: rev_.clear(); break; default: break;
        }
    }

    void run(float* L, float* R, int n) {
        float inL[kTick], inR[kTick];
        std::memcpy(inL, L, n * sizeof(float)); std::memcpy(inR, R, n * sizeof(float));
        const float ramp = 1.0f / (0.010f * sr_);
        // the envelope listens to the input
        for (int i = 0; i < n; ++i) {
            float x = 0.5f * (inL[i] + inR[i]);
            detHp_ += detHpA_ * (x - detHp_); if (detBase_) x -= detHp_;
            detLp_ += detLpA_ * (x - detLp_);
            const float a = std::fabs(detLp_);
            follow_ = a > follow_ ? follow_ + (a - follow_) * 0.3f : follow_ * (1.0f - 30.0f / sr_);
        }
        if (follow_ < 1e-9f) follow_ = 0;
        bends(L, R, n);
        for (int k = 0; k < kBlocks; ++k) {
            const int b = kOrder[flow_][k];
            if (b == BHeat) { heat_.process(L, R, n); continue; }
            if (!runs(b)) {
                if (b == BWarb || b == BCho) { Line* d = b == BWarb ? warb_.d : cho_.d; for (int i = 0; i < n; ++i) { d[0].push(L[i]); d[1].push(R[i]); } }
                continue;
            }
            float on = on_[b];
            for (int i = 0; i < n; ++i) {
                float l = L[i], r = R[i];
                switch (b) {
                case BBits: bits_.tick(l, r); break; case BWarb: warb_.tick(l, r); break; case BComp: comp_.tick(l, r); break;
                case BBass: bass_.tick(l, r); break; case BCho: cho_.tick(l, r); break; case BDel: del_.tick(l, r); break; default: rev_.tick(l, r); break;
                }
                if (on != onT_[b]) on = onT_[b] > on ? std::min(onT_[b], on + ramp) : std::max(onT_[b], on - ramp);
                L[i] += (l - L[i]) * on; R[i] += (r - R[i]) * on;
                if (on >= 1) { L[i] = l; R[i] = r; }
            }
            on_[b] = on;
        }
        for (int i = 0; i < n; ++i) {
            if (flowMix_ != flowTarget_) flowMix_ = flowTarget_ > flowMix_ ? std::min(flowTarget_, flowMix_ + ramp) : std::max(flowTarget_, flowMix_ - ramp);
            if (active_ != activeT_) active_ = activeT_ > active_ ? std::min(activeT_, active_ + ramp) : std::max(activeT_, active_ - ramp);
            vol_ += (volT_ - vol_) * 0.005f; if (std::fabs(volT_ - vol_) < 1e-5f) vol_ = volT_;
            float l = L[i], r = R[i];
            if (flowMix_ < 1) { l = inL[i] + (l - inL[i]) * flowMix_; r = inR[i] + (r - inR[i]) * flowMix_; }
            l *= vol_; r *= vol_;
            // the last safety: nothing above 0.895, untouched under 0.8
            if (std::fabs(l) > 0.8f) l = std::copysign(0.8f + 0.095f * soft((std::fabs(l) - 0.8f) / 0.095f), l);
            if (std::fabs(r) > 0.8f) r = std::copysign(0.8f + 0.095f * soft((std::fabs(r) - 0.8f) / 0.095f), r);
            if (active_ < 1) { l = active_ <= 0 ? inL[i] : inL[i] + (l - inL[i]) * active_; r = active_ <= 0 ? inR[i] : inR[i] + (r - inR[i]) * active_; }
            L[i] = l; R[i] = r;
            if (bLeak_ > 0) { L_[0] = l; L_[1] = r; }
        }
    }

    // the circuit bends that sit in front of the chain; all of them are skipped while Bend is off
    void bends(float* L, float* R, int n) {
        if (bLeak_ <= 0 && bHum_ <= 0 && bJoint_ <= 0 && bSample_ <= 0) { drop_ = dropT_ = 1; return; }
        const float leakA = onePoleG(2200.0f, sr_);
        for (int i = 0; i < n; ++i) {
            float l = L[i], r = R[i];
            if (bHum_ > 0) {                                  // mains hum that rides on the signal
                humPh_ += 50.0f / sr_; if (humPh_ >= 1) humPh_ -= 1;
                const float h = (0.6f * sin01(humPh_) + 0.4f * sin01(3 * humPh_) + 0.25f * (sin01(2 * humPh_) > 0.9f ? 1.0f : 0.0f)) * std::min(0.2f, follow_) * bHum_ * 1.6f;
                l += h; r += h;
            }
            if (bSample_ > 0) {
                clock_ += 1.0f / (1.0f + 50.0f * bSample_ * bSample_);
                if (clock_ >= 1) { clock_ -= 1; heldL_ = l; heldR_ = r; }
                l = heldL_; r = heldR_;
            }
            if (bJoint_ > 0) {                                // a cold solder joint lets go now and then
                if (--dropN_ <= 0) { const float x = std::fabs(bendRng_.next()); dropT_ = x < bJoint_ * 0.55f ? 0.05f : 1.0f; dropN_ = int(sr_ * (0.015f + 0.11f * std::fabs(bendRng_.next()))); }
                drop_ += (dropT_ - drop_) * 0.02f;
                l *= drop_; r *= drop_;
            }
            if (bLeak_ > 0) {                                 // the output finds its way back in; never past +-1
                leakL_ += leakA * (L_[0] - leakL_); leakR_ += leakA * (L_[1] - leakR_);
                l = soft(l + leakL_ * bLeak_ * 0.75f); r = soft(r + leakR_ * bLeak_ * 0.75f);
            }
            L[i] = l; R[i] = r;
        }
    }

  private:
    float sr_ = 44100, m_[kCount] = {}, glide_[kCount] = {};
    Heat heat_; Makeup makeup_;
    Bits bits_; Warble warb_; Comp comp_; BassFocus bass_; Chorus cho_; Delay del_; Reverb rev_;
    float on_[kBlocks] = {}, onT_[kBlocks] = {};
    int count_ = 0, flow_ = 0;
    bool first_ = true, above_ = false, detBase_ = false;
    float flowMix_ = 1, flowTarget_ = 1, vol_ = 1, volT_ = 1, active_ = 1, activeT_ = 1;
    float env_ = 0, gen_ = 0, follow_ = 0, detHp_ = 0, detLp_ = 0, detHpA_ = 0, detLpA_ = 1;
    int genStage_ = 0;
    LfoState lfo_[2];
    double freeBeat_ = 0;
    Rng rng_, bendRng_;
    float bLeak_ = 0, bHum_ = 0, bJoint_ = 0, bSample_ = 0, leakL_ = 0, leakR_ = 0, L_[2] = {}, humPh_ = 0, drop_ = 1, dropT_ = 1, clock_ = 0, heldL_ = 0, heldR_ = 0, wander_ = 0, wanderT_ = 0, hot_ = 0;
    int dropN_ = 0, wanderN_ = 0;
};

}  // namespace kz
#endif
