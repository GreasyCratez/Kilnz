// kz_heat.h - the Heat block: eight drive circuits, dirt, a multimode filter, a two-band equaliser tuned to each circuit,
// wet level, dry / wet mix and a gate (in this order):
//
//   in -+-> Drive > Circuit > Dirt   (2x or 4x oversampled) > DC block > Filter > EQ > Level --+--> Mix --> Gate --> out
//       +-> delayed by the oversampler's latency (dry) ----------------------------------------+
//       +-> gate side chain
//
// All DSP is our own. SPDX-License-Identifier: MIT
#ifndef KZ_HEAT_H
#define KZ_HEAT_H
#include "kz_dsp.h"
#include "kz_params.h"

namespace kz {

constexpr int kLatency = 28;       // samples at the base rate, the same at both qualities

// coefficients one circuit needs, worked out for the oversampled rate (no maths in the sample loop)
struct CircCoef {
    float g = 1, g2 = 1, bias = 0, a = 0, b = 0, c = 0, d = 0;     // gains, then one-pole / filter coefficients
    float e = 0, f = 0, extra = 0, makeup = 1, biasOut = 0;
};

struct CircState {
    float lp1 = 0, lp2 = 0, lp3 = 0, env = 0, mem = 0;
    Svf svf;
    Adaa a1, a2, a3;                // one per clipping stage
    void clear() { lp1 = lp2 = lp3 = env = mem = 0; svf.clear(); a1.clear(); a2.clear(); a3.clear(); }
};

// d = drive 0..1, sr = oversampled rate
inline CircCoef circuitCoef(int circuit, float d, float sr) {
    CircCoef c;
    const float t = d * std::sqrt(d);                  // taper: gentle at the bottom
    auto lp = [sr](float hz) { return onePoleG(hz, sr); };
    switch (circuit) {
    case 0:  // clean boost: a mixer channel pushed hard
        c.g = db2lin(26.0f * t); c.bias = 0.06f; c.a = lp(17000.0f); c.b = lp(90.0f); break;
    case 1:  // saturation: tape, with pre-emphasis, slow memory, head bump and a softer top as it goes
        c.g = db2lin(5.0f + 24.0f * t); c.bias = 0.07f; c.a = lp(3000.0f); c.b = lp(95.0f); c.c = lp(15000.0f - 8000.0f * d); c.d = lp(600.0f); break;
    case 2:  // glow: a tube stage, plus a driven copy of the top
        c.g = db2lin(2.0f + 20.0f * t); c.bias = 0.32f; c.a = lp(3200.0f); c.b = lp(5500.0f); break;
    case 3:  // mid push: a bump round 800 Hz into an uneven diode pair
        c.g = db2lin(6.0f + 30.0f * t); c.bias = 0.17f; c.e = tptG(800.0f, sr); c.f = 1.2f; c.a = lp(110.0f); c.b = lp(6500.0f); break;
    case 4:  // crunch: two tired stages, a notch round zero and a supply that sags
        c.g = db2lin(8.0f + 30.0f * t); c.bias = 0.3f; c.extra = 0.025f + 0.08f * d; c.a = lp(75.0f); c.b = lp(8500.0f); c.c = lp(200.0f); c.d = lp(2.5f); break;
    case 5:  // distortion: the upper mids hit hard, the lows go round
        c.g = db2lin(10.0f + 34.0f * t); c.e = tptG(1700.0f, sr); c.f = 1.0f; c.a = lp(260.0f); c.b = lp(5200.0f); c.c = lp(170.0f); break;
    case 6:  // fuzz: the bias moves with the level, so it splutters and doubles
        c.g = db2lin(12.0f + 30.0f * t); c.bias = 0.55f; c.extra = d; c.a = lp(45.0f); c.b = lp(5000.0f - 1200.0f * d); c.c = lp(120.0f); c.d = lp(14.0f); c.e = lp(6000.0f); break;
    default: // high gain: two clippers with a band cut out between them
        c.g = db2lin(14.0f + 28.0f * t); c.g2 = db2lin(12.0f + 18.0f * t); c.a = lp(140.0f); c.b = lp(7500.0f); c.c = lp(300.0f); c.d = lp(6000.0f); c.e = lp(180.0f); break;
    }
    c.biasOut = soft(c.bias);
    return c;
}

// one sample of a circuit at the oversampled rate
inline float circuit(int which, const CircCoef& c, CircState& s, float x) {
    switch (which) {
    case 0: {
        s.lp2 += c.b * (x - s.lp2);
        const float u = (x + 0.12f * s.lp2) * c.g * 0.62f;
        const float y = (s.a1.softc(u + c.bias) - c.biasOut) * 1.55f;
        s.lp1 += c.a * (y - s.lp1); return s.lp1;
    }
    case 1: {
        s.lp1 += c.a * (x - s.lp1);
        const float pre = x + 0.7f * (x - s.lp1);                    // lift the top going in
        const float v = pre * c.g - 0.35f * s.mem + c.bias;          // the oxide remembers
        const float y = s.a1.softc(v) - c.biasOut;
        s.mem += c.d * (y - s.mem);
        s.lp2 += c.a * (y - s.lp2);
        const float de = y - 0.34f * (y - s.lp2);                    // and take it off coming out
        s.lp3 += c.b * (de - s.lp3);
        s.env += c.c * (de + 0.3f * s.lp3 - s.env); return s.env;
    }
    case 2: {
        const float u = x * c.g;
        float y = s.a1.softc(u * 0.8f + c.bias) - c.biasOut;
        y += 0.09f * y * y;
        s.lp1 += c.a * (x - s.lp1);
        const float air = s.a2.softc((x - s.lp1) * c.g * 3.0f + 0.4f) - 0.3799f;
        y += 0.22f * air;
        s.lp2 += c.b * (y - s.lp2); return y + 0.45f * (y - s.lp2);
    }
    case 3: {
        float v1, v2; s.svf.tick(x, c.e, c.f, v1, v2);
        s.lp1 += c.a * (x - s.lp1);
        const float pre = x - s.lp1 + 2.4f * v1;
        const float u = pre * c.g * 0.6f + c.bias;
        const float y = s.a1.run(u, [](float z) { return diode(z > 0 ? z : z * 0.75f); },
                                 [](float z) { return z > 0 ? diodeF(z) : diodeF(z * 0.75f) * (1.0f / 0.75f); }) - diode(c.bias) - 0.18f * v1;
        s.lp2 += c.b * (y - s.lp2); return s.lp2;
    }
    case 4: {
        s.lp1 += c.a * (x - s.lp1);
        const float u = (x - s.lp1) * c.g;
        const float s1 = s.a1.softc(u * 0.9f + c.bias) - c.biasOut;
        const float dz = c.extra;
        const float w = s.a3.run(s1, [dz](float z) { return z - 0.85f * clampf(z, -dz, dz); },     // the notch round zero
                                 [dz](float z) { return 0.5f * z * z - 0.85f * dz * dz * clampF(z / dz); });
        const float m = std::fabs(w);
        s.env += (m > s.env ? c.c : c.d) * (m - s.env);
        const float bias = -0.42f * s.env;
        const float y = s.a2.cub(1.9f * w + bias) - cubic(bias);
        s.lp2 += c.b * (y - s.lp2); return s.lp2;
    }
    case 5: {
        s.lp3 += c.c * (x - s.lp3);                                   // the low path
        s.lp1 += c.a * (x - s.lp1);
        float v1, v2; s.svf.tick(x - s.lp1, c.e, c.f, v1, v2);
        const float u = (x - s.lp1 + 2.6f * v1) * c.g;
        const float y = s.a1.run(u, [](float z) { return clampf(z, -1.0f, 1.0f) * 0.55f + diode(z) * 0.45f; },
                                 [](float z) { return clampF(z) * 0.55f + diodeF(z) * 0.45f; });
        s.lp2 += c.b * (y - s.lp2); return 0.78f * s.lp2 + soft(s.lp3 * 3.0f) * 0.42f;
    }
    case 6: {
        s.lp3 += c.e * (x - s.lp3); x = s.lp3;                         // a little off the top before the hard part
        const float m = std::fabs(x);
        s.env += (m > s.env ? c.c : c.d) * (m - s.env);
        const float bias = c.bias - 1.25f * clampf(s.env * 4.0f, 0.0f, 1.0f);
        const float u = x * c.g + bias;
        auto clip = [](float z) { return z > 0 ? 0.65f * soft(z * 1.4f) : soft(z * 1.05f); };
        float y = s.a1.run(u, clip, [](float z) { return z > 0 ? softF(z * 1.4f) * (0.65f / 1.4f) : softF(z * 1.05f) * (1.0f / 1.05f); }) - clip(bias);
        const float k = c.extra * 0.3f;                                // folds back near the top, plus the octave ghost
        y = s.a2.run(y, [k](float z) { return z - k * z * z * z + 0.3f * (std::sqrt(z * z + 0.02f) - 0.1414f); },
                     [k](float z) { return 0.5f * z * z * (1.0f - 0.5f * k * z * z) + 0.3f * ghostTable().anti(z); });
        s.lp1 += c.a * (y - s.lp1); y -= s.lp1;
        s.lp2 += c.b * (y - s.lp2); return s.lp2;
    }
    default: {
        s.lp1 += c.a * (x - s.lp1);
        const float s1 = s.a1.clip1((x - s.lp1) * c.g);
        s.lp2 += c.b * (s1 - s.lp2);
        s.lp3 += c.c * (s.lp2 - s.lp3);
        const float mid = s.lp2 - 0.6f * s.lp3;
        const float s2 = s.a2.cub(mid * c.g2 + 0.04f) - 0.059968f;
        s.env += c.d * (s2 - s.env);
        s.mem += c.e * (s.env - s.mem); return s.env + 0.55f * s.mem;
    }
    }
}

// Level matching: how loud each circuit comes out on a -18 dBFS test sound at nine drive settings.
struct Makeup {
    float t[kCircuits][9];
    Makeup() {
        softTable(); diodeTable(); ghostTable();              // built here, never in the audio thread
        const float sr = 88200.0f;
        float test[4096];
        for (int i = 0; i < 4096; ++i) test[i] = 0.14f * sin01(110.0f * i / sr) + 0.07f * sin01(523.0f * i / sr) + 0.035f * sin01(2637.0f * i / sr);
        double in = 0; for (int i = 1024; i < 4096; ++i) in += double(test[i]) * test[i];
        for (int k = 0; k < kCircuits; ++k)
            for (int j = 0; j < 9; ++j) {
                const CircCoef c = circuitCoef(k, j / 8.0f, sr); CircState s;
                double e = 0, dc = 0;
                for (int i = 0; i < 4096; ++i) { const float y = circuit(k, c, s, test[i]); if (i >= 1024) { e += double(y) * y; dc += y; } }
                e = std::max(1e-9, e - dc * dc / 3072.0);
                // full matching at low drive, a touch hotter as the drive comes up
                t[k][j] = float(std::pow(in / e, 0.48)) * db2lin(1.5f * j / 8.0f);
            }
    }
    float at(int k, float d) const { const float p = clampf(d, 0.0f, 1.0f) * 8.0f; const int i = std::min(7, int(p)); return t[k][i] + (t[k][i + 1] - t[k][i]) * (p - i); }
};

// EQ per circuit: low shelf Hz / dB at the end, high shelf Hz / dB at the end
constexpr float kEq[kCircuits][4] = {{100, 12, 8000, 12}, {90, 10, 5000, 11}, {160, 11, 7000, 14}, {260, 12, 3200, 12},
                                     {120, 13, 4200, 12}, {80, 15, 2800, 14}, {210, 14, 2300, 13}, {110, 12, 4000, 16}};

struct HeatSet {                    // already modulated, updated every control tick
    int circuit = 1, type = 0, os = 2;
    float drive = 0.4f, level = 1, mix = 1, freqL = 10000, freqR = 10000, reso = 0, eqLo = 0, eqHi = 0, dirt = 0;
    bool filterOn = true;
    float gateThr = 0, gateFloor = 0, gateHold = 0, gateRel = 0.2f;   // threshold linear, 0 = off
    float starve = 0, heatBias = 0;
    int diode = 0;
};

class Heat {
  public:
    void prepare(float rate) {
        sr_ = rate;
        for (auto& r : ramps_) r = Ramp();
        fade_ = 0; first_ = true; cur_ = -1; prev_ = -1;
        reset();
    }
    void reset() {
        for (int c = 0; c < 2; ++c) {
            up1_[c].clear(); dn1_[c].clear(); up2_[c].clear(); dn2_[c].clear(); st_[c].clear(); stPrev_[c].clear(); std::memset(pad2_[c], 0, sizeof pad2_[c]);
            dc_[c] = dcIn_[c] = 0; flt_[c].clear(); lp1_[c] = 0; dirtLp_[c] = 0;
        }
        for (auto& d : dry_) std::memset(d, 0, sizeof d);
        for (auto& d : pad_) std::memset(d, 0, sizeof d);
        lo_.clear(); hi_.clear(); pos_ = padPos_ = 0; genv_ = 0; hold_ = 0; ggain_ = 1; p2_ = 0;
    }

    // every `tick` samples: coefficients for the next stretch
    void control(const HeatSet& s, const Makeup& mk, int tick) {
        const bool snap = first_; first_ = false;
        osWant_ = s.os; if (snap) { setOs(s.os); dip_ = 1; }
        const float osr = sr_ * os_;
        if (cur_ != s.circuit) {
            if (cur_ >= 0 && !snap) { prev_ = cur_; prevCoef_ = coef_; prevMk_ = mkNow_; for (int c = 0; c < 2; ++c) stPrev_[c] = st_[c]; for (int c = 0; c < 2; ++c) st_[c].clear(); fade_ = 1.0f; }
            cur_ = s.circuit; dr_ = s.drive; eqCirc_ = -1; mkSnap_ = true;
        }
        dr_ = snap ? s.drive : dr_ + 0.25f * (s.drive - dr_);
        if (std::fabs(s.drive - dr_) < 1e-4f) dr_ = s.drive;
        coef_ = circuitCoef(cur_, dr_, osr);
        coef_.bias += s.heatBias; coef_.biasOut = soft(coef_.bias);
        mkNow_ = mk.at(cur_, dr_);
        if (mkSnap_) { mkCur_ = mkNow_; mkSnap_ = false; }
        fadeStep_ = 1.0f / (0.015f * osr);
        diode_ = s.diode; starve_ = s.starve;
        dirtGain_ = 1.0f + 9.0f * s.dirt * s.dirt; dirtAmt_ = s.dirt; dirtNorm_ = 1.28f / std::sqrt(dirtGain_);

        // EQ
        eqLoDb_ = snap ? s.eqLo : eqLoDb_ + 0.08f * (s.eqLo - eqLoDb_);
        eqHiDb_ = snap ? s.eqHi : eqHiDb_ + 0.08f * (s.eqHi - eqHiDb_);
        if (std::fabs(s.eqLo - eqLoDb_) < 0.01f) eqLoDb_ = s.eqLo;
        if (std::fabs(s.eqHi - eqHiDb_) < 0.01f) eqHiDb_ = s.eqHi;
        if (eqCirc_ != cur_ || eqLoDb_ != setLo_ || eqHiDb_ != setHi_) {
            eqCirc_ = cur_; setLo_ = eqLoDb_; setHi_ = eqHiDb_;
            lo_.set(false, kEq[cur_][0], eqLoDb_ * kEq[cur_][1], sr_, snap ? 1 : tick);
            hi_.set(true, kEq[cur_][2], eqHiDb_ * kEq[cur_][3], sr_, snap ? 1 : tick);
        }

        // filter: g and k per channel and four output weights (input, band, low, one-pole low), ramped
        const float r = clampf(s.reso, 0.0f, 1.0f), k = 2.0f - 1.9f * r * (2.0f - r);
        float w[4] = {1, 0, 0, 0};
        if (s.filterOn) {
            const float comp = 1.0f / (1.0f + 0.7f * r);       // keep a high peak in the house
            switch (s.type) {
            case 0: w[0] = 0; w[2] = comp; break;                                             // LP2
            case 1: w[0] = 0; w[3] = comp; w[1] = 1.6f * r * r * comp; break;                  // LP1 (a little edge)
            case 2: w[0] = 0; w[1] = k + 2.2f * r * comp; break;                              // BP
            case 3: w[0] = comp; w[3] = -comp; w[1] = 1.6f * r * r * comp; break;              // HP1
            case 4: w[0] = comp; w[1] = -k * comp; w[2] = -comp; break;                       // HP2
            case 5: w[0] = 1; w[1] = -k; break;                                               // band stop
            default: w[0] = 1; w[1] = k * (1.0f + 3.5f * r); break;                           // peak
            }
        }
        const float inv = 1.0f / float(tick);
        const float fr[2] = {s.freqL, s.freqR};
        for (int c = 0; c < 2; ++c) {
            ramps_[c].to(tptG(fr[c], sr_), inv, snap);
            const float g = ramps_[c].t;
            ramps_[2 + c].to(g / (1.0f + g), inv, snap);       // one-pole coefficient
        }
        ramps_[4].to(k, inv, snap);
        for (int i = 0; i < 4; ++i) ramps_[5 + i].to(w[i], 0.0f, snap, 1.0f - std::exp(-float(tick) / (0.006f * sr_)), inv);
        ramps_[9].to(s.level, inv, snap);
        if (snap) mkCur_ = mkNow_;
        ramps_[10].to(s.mix, inv, snap);
        ramps_[11].to(s.level, inv, snap);

        gateThr_ = s.gateThr; gateFloor_ = s.gateFloor; gateHoldN_ = int(s.gateHold * sr_);
        gateUp_ = 1.0f - std::exp(-1.0f / (0.0008f * sr_)); gateDown_ = 1.0f - std::exp(-1.0f / (std::max(0.002f, s.gateRel) * 0.35f * sr_));
        gateFall_ = std::exp(-1.0f / (0.012f * sr_));
    }

    // in place, n samples at the base rate
    void process(float* L, float* R, int n) {
        float* io[2] = {L, R};
        for (int i = 0; i < n; ++i) {
            float v[12]; for (int k = 0; k < 12; ++k) v[k] = ramps_[k].next();
            float dryOut[2], wetOut[2], det = 0;
            const float in[2] = {L[i], R[i]};
            det = std::max(std::fabs(in[0]), std::fabs(in[1]));
            const float fade = fade_;
            float f = fade_;
            if (mkCur_ != mkNow_) { mkCur_ += (mkNow_ - mkCur_) * 0.02f; if (std::fabs(mkNow_ - mkCur_) < 1e-4f) mkCur_ = mkNow_; }
            if (osWant_ != os_) { dip_ -= 1.0f / 128.0f; if (dip_ <= 0) { dip_ = 0; setOs(osWant_); } } else if (dip_ < 1) dip_ = std::min(1.0f, dip_ + 1.0f / 256.0f);
            for (int c = 0; c < 2; ++c) {
                // dry path, late by the oversampler
                dryOut[c] = dry_[c][(pos_ - kLatency) & 63]; dry_[c][pos_ & 63] = in[c];
                float x = in[c];
                if (starve_ > 0) x = clampf(x, -(1.0f - 0.93f * starve_), 0.7f * (1.0f - 0.9f * starve_)) * (1.0f + 2.5f * starve_);
                float two[2], four[4], out2[2];
                up1_[c].up(x, two);
                f = fade;
                if (os_ == 4) {
                    for (int h = 0; h < 2; ++h) {
                        up2_[c].up(two[h], four + 2 * h);
                        for (int q = 0; q < 2; ++q) four[2 * h + q] = one(c, four[2 * h + q], f);
                    }
                    for (int h = 0; h < 2; ++h) {
                        float d[2];
                        for (int q = 0; q < 2; ++q) { d[q] = pad2_[c][0]; pad2_[c][0] = pad2_[c][1]; pad2_[c][1] = four[2 * h + q]; }   // two samples at 4x, so the total is whole
                        out2[h] = dn2_[c].down(d);
                    }
                } else {
                    for (int h = 0; h < 2; ++h) out2[h] = one(c, two[h], f);
                }
                float y = dn1_[c].down(out2);
                if (os_ != 4) { const float z = pad_[c][p2_]; pad_[c][p2_] = y; y = z; }        // 2x: five samples more, same latency as 4x
                // DC block at 8 Hz
                const float h = y - dcIn_[c] + (1.0f - 50.0f / sr_) * dc_[c]; dcIn_[c] = y; dc_[c] = h;
                // filter
                float v1, v2; flt_[c].tick(h, v[c], v[4], v1, v2);
                const float t = (h - lp1_[c]) * v[2 + c], l1 = t + lp1_[c]; lp1_[c] = l1 + t;
                float fo = v[5] * h + v[6] * v1 + v[7] * v2 + v[8] * l1;
                if (std::fabs(fo) > 1.2f) fo = std::copysign(1.2f + 0.6f * soft((std::fabs(fo) - 1.2f) / 0.6f), fo);   // bounded resonance
                fo = hi_.tick(c, lo_.tick(c, fo));
                if (c == 1) { lo_.glide(); hi_.glide(); }
                wetOut[c] = fo * v[9] * dip_;
            }
            if (fade_ > 0) { fade_ -= fadeStep_ * float(os_); if (fade_ < 0) fade_ = 0; }
            ++pos_; p2_ = p2_ + 1 == 5 ? 0 : p2_ + 1;
            // gate on the whole block, listening to the input
            genv_ = det > genv_ ? det : genv_ * gateFall_;
            float target = 1.0f;
            if (gateThr_ > 0) {
                if (genv_ > gateThr_) hold_ = gateHoldN_; else if (hold_ > 0) --hold_;
                target = genv_ > gateThr_ || hold_ > 0 ? 1.0f : gateFloor_;
            }
            ggain_ += (target > ggain_ ? gateUp_ : gateDown_) * (target - ggain_);
            if (std::fabs(target - ggain_) < 1e-5f) ggain_ = target;
            for (int c = 0; c < 2; ++c) io[c][i] = (dryOut[c] * (1.0f - v[10]) + wetOut[c] * v[10]) * ggain_;
        }
    }
    float gateGain() const { return ggain_; }

  private:
    void setOs(int os) {
        if (os == os_) return;
        os_ = os;
        for (int c = 0; c < 2; ++c) { up2_[c].clear(); dn2_[c].clear(); std::memset(pad2_[c], 0, sizeof pad2_[c]); }
        std::memset(pad_, 0, sizeof pad_);
    }
    struct Ramp {
        float v = 0, d = 0, t = 0; int left = 0;
        void to(float x, float inv, bool snap, float soften = 0, float inv2 = 0) {
            if (soften > 0) { t = std::fabs(x - t) < 1e-4f ? x : t + soften * (x - t); inv = inv2; x = t; } else t = x;
            if (snap) { v = t = x; d = 0; left = 0; return; }
            d = (x - v) * inv; left = inv > 0 ? int(1.0f / inv + 0.5f) : 0;
        }
        float next() { if (left > 0) { v += d; --left; } return v; }
    };

    // drive, circuit (crossfading from the last one), diode bend, dirt: one oversampled sample
    float one(int c, float x, float& fade) {
        float y = circuit(cur_, coef_, st_[c], x);
        if (fade > 0) {
            const float old = circuit(prev_, prevCoef_, stPrev_[c], x) * (prevMk_ / std::max(1e-3f, mkNow_));
            y += (old - y) * fade;
            fade -= fadeStep_; if (fade < 0) fade = 0;
        }
        if (diode_ == 1) y = y > 0 ? 0.4f * soft(y * 4.0f) : 0.62f * soft(y * 2.0f);      // germanium: low, leaky, lopsided
        else if (diode_ == 2) y = clampf(y * 2.6f, -0.62f, 0.62f);                         // LEDs: later, harder, louder
        if (dirtAmt_ > 0) y += dirtAmt_ * ((soft(y * dirtGain_ + 0.1f) - 0.0997f) * dirtNorm_ - y);
        return y * mkCur_;
    }

    float sr_ = 44100;
    int os_ = 2, cur_ = -1, prev_ = -1, diode_ = 0, eqCirc_ = -1;
    bool first_ = true;
    CircCoef coef_, prevCoef_;
    CircState st_[2], stPrev_[2];
    float dr_ = 0, mkNow_ = 1, prevMk_ = 1, fade_ = 0, fadeStep_ = 0, starve_ = 0, dirtAmt_ = 0, dirtGain_ = 1;
    float eqLoDb_ = 0, eqHiDb_ = 0, setLo_ = 0, setHi_ = 0, mkCur_ = 1, dip_ = 1, dirtNorm_ = 1;
    int osWant_ = 2;
    bool mkSnap_ = false;
    HalfBand<24> up1_[2], dn1_[2];
    HalfBand<10> up2_[2], dn2_[2];
    float pad2_[2][2] = {}, pad_[2][5] = {}, dry_[2][64] = {}, dc_[2] = {}, dcIn_[2] = {}, lp1_[2] = {}, dirtLp_[2] = {};
    int pos_ = 0, padPos_ = 0, p2_ = 0, hold_ = 0, gateHoldN_ = 0;
    Svf flt_[2];
    Shelf lo_, hi_;
    Ramp ramps_[12];
    float genv_ = 0, ggain_ = 1, gateThr_ = 0, gateFloor_ = 0, gateUp_ = 1, gateDown_ = 1, gateFall_ = 0.99f;
};

}  // namespace kz
#endif
