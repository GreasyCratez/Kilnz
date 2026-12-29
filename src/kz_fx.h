// kz_fx.h - the seven digital blocks: bits, warble, compressor, bass focus, chorus, delay, reverb.
// Each one works in place on a stereo pair, one sample at a time; control() sets it up every tick.
// SPDX-License-Identifier: MIT
#ifndef KZ_FX_H
#define KZ_FX_H
#include "kz_dsp.h"
#include "kz_params.h"

namespace kz {

// a value that can be modulated, already in its own unit
struct FxSet {
    const float* p = nullptr;       // the whole parameter list, modulated
    float sr = 44100, bpm = 120;
};

// negative = low pass, positive = high pass, 0 = off (-64..63): two one-poles
struct TiltFilter {
    float a = 1, z[2][2] = {};
    int mode = 0;
    void set(float v, float sr) {
        const int want = v < -0.5f ? -1 : v > 0.5f ? 1 : 0;
        if (want != mode) { std::memset(z, 0, sizeof z); mode = want; }
        if (mode < 0) a = onePoleG(18000.0f * fexp2(v / 64.0f * 7.0f), sr);
        if (mode > 0) a = onePoleG(20.0f * fexp2(v / 63.0f * 8.2f), sr);
    }
    float tick(int c, float x) {
        if (!mode) return x;
        z[c][0] += a * (x - z[c][0]);
        const float y = mode < 0 ? z[c][0] : x - z[c][0];
        z[c][1] += a * (y - z[c][1]);
        return mode < 0 ? z[c][1] : y - z[c][1];
    }
};

struct Bits {
    float phase = 0, inc = 1, held[2] = {}, step = 0;
    Sm mix;
    TiltFilter f;
    void clear() { mix.restart(); phase = 0; held[0] = held[1] = 0; std::memset(f.z, 0, sizeof f.z); }
    void control(const FxSet& s) {
        const float r = clampf(s.p[kBitsRate] / 127.0f, 0, 1);
        inc = r <= 0 ? 1.0f : 1.0f / (1.0f + r * r * 70.0f * s.sr / 48000.0f);
        const float bits = clampf(s.p[kBitsDepth], 2, 16);
        step = bits >= 15.999f ? 0.0f : fexp2(1.0f - bits);
        f.set(s.p[kBitsFilter], s.sr);
        mix.to(s.p[kBitsMix] / 127.0f);
    }
    void tick(float& l, float& r) {
        float in[2] = {l, r};
        phase += inc;
        const bool take = phase >= 1.0f;
        if (take) phase -= 1.0f;
        float* out[2] = {&l, &r};
        const float m = mix.next();
        for (int c = 0; c < 2; ++c) {
            if (take) held[c] = step > 0 ? std::floor(in[c] / step + 0.5f) * step : in[c];
            const float w = f.tick(c, held[c]);
            *out[c] = in[c] + (w - in[c]) * m;
        }
    }
};

struct Warble {
    Line d[2];
    Rng rng, noise;
    float ph = 0, ph2 = 0, inc = 0, depth = 0, base = 0, rnd = 0, rndT = 0, rndCount = 0, sr = 44100;
    float hpA = 0, lpA = 1, nA = 0, nLev = 0, stereo = 0, env = 0, envA = 0.001f;
    Sm mix, deep, hpS, lpS;
    float hp[2] = {}, lp[2] = {}, nz[2] = {}, smooth[2] = {};
    bool random = false;
    void alloc() { for (auto& x : d) x.alloc(4096); }
    void clear() { mix.restart(); deep.restart(); hpS.restart(); lpS.restart(); ph = ph2 = rnd = rndT = rndCount = env = 0; hp[0] = hp[1] = lp[0] = lp[1] = nz[0] = nz[1] = 0; smooth[0] = smooth[1] = 0; rng.s = 0x2468ace1u; noise.s = 0x13579bdfu; }
    void control(const FxSet& s) {
        sr = s.sr;
        depth = s.p[kWarbDepth] / 127.0f;
        const float sp = s.p[kWarbSpeed] / 127.0f;
        random = sp <= 0.001f;
        inc = (random ? 2.2f : 0.15f * fexp2(sp * 5.6f)) / sr;
        const float b = s.p[kWarbBase] / 127.0f, w = s.p[kWarbWidth] / 127.0f;
        const float lo = 20.0f * fexp2(b * 7.0f), hi = lo * fexp2(w * 10.0f);
        hpA = b <= 0 ? 0.0f : onePoleG(lo, sr); lpA = w >= 0.999f ? 1.0f : onePoleG(hi, sr);
        const float n = s.p[kWarbNoise] / 127.0f;
        nLev = n * n * 0.09f; nA = onePoleG(30.0f * fexp2(s.p[kWarbHpf] / 127.0f * 8.0f), sr);
        stereo = s.p[kWarbStereo] / 127.0f; mix.to(s.p[kWarbMix] / 127.0f); deep.to(depth); hpS.to(hpA); lpS.to(lpA);
        envA = onePoleG(6.0f, sr);
    }
    void tick(float& l, float& r) {
        const float in[2] = {l, r};
        d[0].push(l); d[1].push(r);
        ph += inc; if (ph >= 1) ph -= 1;
        ph2 += inc * 6.3f; if (ph2 >= 1) ph2 -= 1;
        if (random && --rndCount <= 0) { rndT = rng.next(); rndCount = sr * (0.08f + 0.25f * std::fabs(rng.next())); }
        rnd += (rndT - rnd) * (8.0f / sr);
        const float peak = std::max(std::fabs(l), std::fabs(r));
        env += (peak - env) * (peak > env ? envA * 8.0f : envA);
        const float gate = clampf(env * 30.0f, 0.0f, 1.0f);
        float* out[2] = {&l, &r};
        const float dp = deep.next(), hA = hpS.next(), lA = lpS.next(), mx = mix.next();
        const float base_ = 0.0045f * sr, sweep = dp * dp * 0.0038f * sr;
        for (int c = 0; c < 2; ++c) {
            const float off = c ? stereo * 0.25f : 0.0f;
            const float m = random ? rnd * (c ? 1.0f - 1.6f * stereo : 1.0f) + 0.15f * sin01(ph2 + off) : 0.85f * sin01(ph + off) + 0.15f * sin01(ph2 + off);
            smooth[c] += (base_ + sweep * clampf(m, -1.0f, 1.0f) - smooth[c]) * (60.0f / sr);
            if (d[c].filled <= 1) smooth[c] = base_;
            float w = d[c].read(std::max(1.0f, smooth[c]));
            if (nLev > 0) {
                const float z = noise.next() * nLev * gate;
                nz[c] += nA * (z - nz[c]); w += z - nz[c];
            }
            hp[c] += hA * (w - hp[c]); w -= hp[c];
            lp[c] += lA * (w - lp[c]); w = lp[c];
            *out[c] = in[c] + (w - in[c]) * mx;
        }
    }
};

struct Comp {
    static constexpr float kRatios[8] = {1.5f, 2, 3, 4, 6, 8, 16, 20};
    float env = 0, atk = 0.1f, rel = 0.001f, gr = 0;
    Sm thr, slope, make, mix;
    TiltFilter sc;
    void clear() { thr.restart(); slope.restart(); make.restart(); mix.restart(); env = 0; gr = 0; std::memset(sc.z, 0, sizeof sc.z); }
    static float attackSeconds(float v) { return 0.0001f * std::pow(2000.0f, v / 127.0f); }     // 0.1 .. 200 ms
    static float releaseSeconds(float v) { return 0.01f * std::pow(200.0f, v / 127.0f); }       // 10 ms .. 2 s
    void control(const FxSet& s) {
        atk = 1.0f - std::exp(-1.0f / (attackSeconds(s.p[kCompAtk]) * s.sr));
        rel = 1.0f - std::exp(-1.0f / (releaseSeconds(s.p[kCompRel]) * s.sr));
        thr.to(s.p[kCompThr]);
        slope.to(1.0f - 1.0f / kRatios[std::min(7, std::max(0, int(s.p[kCompRatio] + 0.5f)))]);
        make.to(s.p[kCompGain]);
        sc.set(s.p[kCompSc], s.sr);
        mix.to(s.p[kCompMix] / 127.0f);
    }
    void tick(float& l, float& r) {
        const float a = std::max(std::fabs(sc.tick(0, l)), std::fabs(sc.tick(1, r)));
        env += (a - env) * (a > env ? atk : rel);
        const float over = 6.0206f * flog2(env + 1e-9f) - thr.next(), sl = slope.next();
        float cut = 0;                                    // soft knee, 6 dB wide
        if (over >= 3) cut = over * sl;
        else if (over > -3) cut = (over + 3) * (over + 3) / 12.0f * sl;
        gr = cut;
        const float g = fexp2((make.next() - cut) * 0.166096f), mx = mix.next();
        l += (l * g - l) * mx; r += (r * g - r) * mx;
    }
};
constexpr float Comp::kRatios[8];

struct BassFocus {
    Svf lp1[2], lp2[2], hp1[2], hp2[2];
    float g = 0.01f, mono = 0, monoT = 0;
    Sm lo, hi;
    void clear() { lo.restart(); hi.restart(); for (int c = 0; c < 2; ++c) { lp1[c].clear(); lp2[c].clear(); hp1[c].clear(); hp2[c].clear(); } mono = monoT; }
    void control(const FxSet& s) {
        g = tptG(40.0f * fexp2(s.p[kBassXover] / 127.0f * 3.64f), s.sr);
        const float a = s.p[kBassLo] / 127.0f, b = s.p[kBassHi] / 127.0f;
        lo.to(a * a); hi.to(b * b); monoT = s.p[kBassMode] > 1.5f ? 1.0f : 0.0f;
    }
    void tick(float& l, float& r) {
        const float in[2] = {l, r}, k = 1.41421356f;
        float low[2], high[2], v1, v2;
        for (int c = 0; c < 2; ++c) {
            lp1[c].tick(in[c], g, k, v1, v2); const float a = v2;
            lp2[c].tick(a, g, k, v1, v2); low[c] = v2;
            hp1[c].tick(in[c], g, k, v1, v2); const float h = in[c] - k * v1 - v2;
            hp2[c].tick(h, g, k, v1, v2); high[c] = h - k * v1 - v2;
        }
        mono += (monoT - mono) * 0.002f;
        const float m = 0.5f * (low[0] + low[1]);
        const float a = lo.next(), b = hi.next();
        l = (low[0] + (m - low[0]) * mono) * a + high[0] * b;
        r = (low[1] + (m - low[1]) * mono) * a + high[1] * b;
    }
};

struct Chorus {
    Line d[2];
    float ph = 0, inc = 0, sr = 44100;
    Sm depth, width, mix;
    void alloc() { for (auto& x : d) x.alloc(4096); }
    void clear() { depth.restart(); width.restart(); mix.restart(); ph = 0; }
    void control(const FxSet& s) {
        sr = s.sr;
        depth.to(s.p[kChoDepth] / 127.0f * 0.0055f * sr);
        inc = 0.05f * fexp2(s.p[kChoSpeed] / 127.0f * 7.0f) / sr;
        width.to(s.p[kChoWidth] / 127.0f);
        mix.to(s.p[kChoMix] / 127.0f);
    }
    void tick(float& l, float& r) {
        d[0].push(l); d[1].push(r);
        ph += inc; if (ph >= 1) ph -= 1;
        float* out[2] = {&l, &r};
        const float dp = depth.next(), wd = width.next(), mx = mix.next();
        for (int c = 0; c < 2; ++c) {
            const float off = c ? 0.5f * wd : 0.0f;
            const float a = d[c].read(0.011f * sr + dp * sin01(ph + off));
            const float b = d[c].read(0.017f * sr + dp * sin01(ph + off + 0.33f));
            const float w = 0.5f * (a + b);
            *out[c] = *out[c] * (1.0f - 0.4f * mx) + w * 0.75f * mx;
        }
    }
};

// Delay times are in 128th notes; a time longer than the memory is halved until it fits.
struct Delay {
    static constexpr float kMaxSeconds = 6.0f;
    Line d[2];
    float cur = 1000, next = 1000, fade = 0, fadeStep = 0.001f, fb = 0, hpA = 0, lpA = 1, feed = 0, feedStep = 0.001f;
    Sm width, dry, wet;
    float hp[2] = {}, lp[2] = {};
    bool ping = false, first = true;
    void alloc() { for (auto& x : d) x.alloc(uint32_t(kMaxSeconds * 96000.0f) + 8); }
    void clear() { for (auto& x : d) x.restart(); hp[0] = hp[1] = lp[0] = lp[1] = 0; fade = 0; first = true; feed = 0; width.restart(); dry.restart(); wet.restart(); }
    static float seconds(float index, float bpm) {
        float s = kTime128[std::min(kTimes - 1, std::max(0, int(index + 0.5f)))] / 128.0f * 240.0f / clampf(bpm, 20.0f, 999.0f);
        while (s > kMaxSeconds) s *= 0.5f;
        return s;
    }
    void control(const FxSet& s) {
        const float want = std::floor(seconds(s.p[kDelTime], s.bpm) * s.sr + 0.5f);
        if (first) { cur = next = want; first = false; }
        else if (fade <= 0 && want != cur) { next = want; fade = 1; }
        fadeStep = 1.0f / (0.04f * s.sr);
        const float f = s.p[kDelFeed] / 127.0f; fb = f * 1.15f;
        ping = s.p[kDelPing] > 0.5f; width.to(clampf(s.p[kDelWidth] / 63.0f, -1.0f, 1.0f));
        feedStep = 1.0f / (0.01f * s.sr);
        hpA = onePoleG(20.0f * fexp2(s.p[kDelHpf] / 127.0f * 7.6f), s.sr);
        const float t = s.p[kDelLpf] / 127.0f;
        lpA = t >= 0.999f ? 1.0f : onePoleG(200.0f * fexp2(t * 6.64f), s.sr);
        const float m = s.p[kDelMix] / 127.0f * 1.5707963f;
        dry.to(std::min(1.0f, std::cos(m) * 1.1f)); wet.to(std::sin(m));
    }
    void tick(float& l, float& r) {
        float tap[2];
        for (int c = 0; c < 2; ++c) {
            const uint32_t a = uint32_t(cur);
            tap[c] = d[c].tap(a);
            if (fade > 0) tap[c] = tap[c] * fade + d[c].tap(uint32_t(next)) * (1.0f - fade);
        }
        if (fade > 0) { fade -= fadeStep; if (fade <= 0) { fade = 0; cur = next; } }
        const float in[2] = {ping ? 0.5f * (l + r) : l, ping ? 0.0f : r};
        for (int c = 0; c < 2; ++c) {
            float w = tap[ping ? 1 - c : c] * fb;
            hp[c] += hpA * (w - hp[c]); w -= hp[c];
            lp[c] += lpA * (w - lp[c]); w = lp[c];
            d[c].push(in[c] * feed + soft(w));                // the loop can never pass +-1
        }
        if (feed < 1) feed = std::min(1.0f, feed + feedStep);        // the input fades in, so the first repeat has no edge
        const float wdt = width.next();
        float wl = tap[0], wr = tap[1];
        if (ping) {                                           // width sets how far apart the two sides sit
            const float s = 0.5f + 0.5f * std::fabs(wdt), t = 1.0f - s;
            const float a = wl * s + wr * t, b = wr * s + wl * t;
            wl = wdt < 0 ? b : a; wr = wdt < 0 ? a : b;
        } else {                                              // width places the repeats left or right
            wl *= 1.0f - std::max(0.0f, wdt); wr *= 1.0f + std::min(0.0f, wdt);
        }
        const float dg = dry.next(), wg = wet.next();
        l = l * dg + wl * wg; r = r * dg + wr * wg;
    }
};

// eight delay lines, Hadamard mixed, two input diffusers a side, high shelf damping in the loop
struct Reverb {
    static constexpr int N = 8;
    Line pre[2], line[N], ap[4];
    float len[N] = {}, gain[N] = {}, damp[N] = {}, apLen[4] = {};
    float dampA = 0.5f, dampG = 0.7f, hpA = 0, lpA = 1, preN = 1, hp[2] = {}, lp[2] = {}, feed = 0, feedStep = 0.001f;
    Sm dry, wet;
    float setSr = 0;
    void alloc() {
        for (auto& x : pre) x.alloc(uint32_t(0.21f * 96000));
        for (auto& x : line) x.alloc(uint32_t(0.09f * 96000));
        for (auto& x : ap) x.alloc(2048);
    }
    void clear() { for (auto& x : pre) x.restart(); for (auto& x : line) x.restart(); for (auto& x : ap) x.restart(); std::memset(damp, 0, sizeof damp); feed = 0; dry.restart(); wet.restart(); hp[0] = hp[1] = lp[0] = lp[1] = 0; }
    static float rt60(float v) { return 0.25f * std::pow(120.0f, v / 127.0f); }     // 0.25 .. 30 s
    void control(const FxSet& s) {
        static const float ms[N] = {29.7f, 37.1f, 41.3f, 43.9f, 53.1f, 59.9f, 68.3f, 73.7f}, apMs[4] = {4.7f, 7.9f, 5.3f, 8.9f};
        if (setSr != s.sr) { setSr = s.sr; for (int i = 0; i < N; ++i) len[i] = std::floor(ms[i] * 0.001f * s.sr) + 1; for (int i = 0; i < 4; ++i) apLen[i] = std::floor(apMs[i] * 0.001f * s.sr); }
        const float t = rt60(s.p[kRevDecay]);
        for (int i = 0; i < N; ++i) gain[i] = std::pow(10.0f, -3.0f * len[i] / (s.sr * t));
        dampA = onePoleG(500.0f * fexp2(s.p[kRevFreq] / 127.0f * 5.0f), s.sr); dampG = s.p[kRevGain] / 127.0f;
        preN = std::max(1.0f, std::floor(s.p[kRevPre] / 127.0f * 0.2f * s.sr));
        hpA = onePoleG(20.0f * fexp2(s.p[kRevHpf] / 127.0f * 7.0f), s.sr);
        const float l = s.p[kRevLpf] / 127.0f;
        lpA = l >= 0.999f ? 1.0f : onePoleG(300.0f * fexp2(l * 6.0f), s.sr);
        const float m = s.p[kRevMix] / 127.0f * 1.5707963f;
        dry.to(std::min(1.0f, std::cos(m) * 1.1f)); wet.to(std::sin(m) * 0.6f);
        feedStep = 1.0f / (0.01f * s.sr);
    }
    float allpass(int i, float x) { const float z = ap[i].tap(uint32_t(apLen[i])), v = x - 0.6f * z; ap[i].push(v); return z + 0.6f * v; }
    void tick(float& l, float& r) {
        if (feed < 1) feed = std::min(1.0f, feed + feedStep);
        pre[0].push(l * feed); pre[1].push(r * feed);
        const float a = allpass(1, allpass(0, pre[0].tap(uint32_t(preN)))), b = allpass(3, allpass(2, pre[1].tap(uint32_t(preN))));
        float x[N];
        for (int i = 0; i < N; ++i) {
            const float y = line[i].tap(uint32_t(len[i]));
            damp[i] += dampA * (y - damp[i]);
            x[i] = (damp[i] + dampG * (y - damp[i])) * gain[i];
            if (std::fabs(x[i]) < 1e-18f) x[i] = 0;
        }
        float wl = x[0] - x[2] + x[4] - x[6], wr = x[1] - x[3] + x[5] - x[7];
        for (int step = 1; step < N; step <<= 1)
            for (int i = 0; i < N; i += step << 1)
                for (int j = i; j < i + step; ++j) { const float p = x[j], q = x[j + step]; x[j] = p + q; x[j + step] = p - q; }
        for (int i = 0; i < N; ++i) line[i].push(x[i] * 0.353553f + (i & 1 ? b : a) * 0.5f);
        hp[0] += hpA * (wl - hp[0]); wl -= hp[0]; lp[0] += lpA * (wl - lp[0]); wl = lp[0];
        hp[1] += hpA * (wr - hp[1]); wr -= hp[1]; lp[1] += lpA * (wr - lp[1]); wr = lp[1];
        const float dg = dry.next(), wg = wet.next();
        l = l * dg + wl * wg; r = r * dg + wr * wg;
    }
};

}  // namespace kz
#endif
