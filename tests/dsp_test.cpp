// Kilnz DSP tests: they drive the plugin class itself. Build and run: python tools/run_tests.py
// SPDX-License-Identifier: MIT
#include "mpc_plugin.h"
#include "gc_preset_report.h"
#undef GC_PLUGIN_ENTRY
#define GC_PLUGIN_ENTRY(X)
#include "../src/Kilnz.cpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

using namespace kz;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; std::printf("FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

typedef std::vector<float> Buf;
static double FS = 44100.0;
static const double TAU = 6.283185307179586;

struct Plug {
    std::unique_ptr<Kilnz> p{new Kilnz};
    double bpm = 120, ppq = 0; bool playing = false;
    Plug() { p->prepare(FS, 512); }
    void set(int i, float v) { p->set(i, v); }
    void run(Buf& L, Buf& R, int block = 128) {
        for (size_t at = 0; at < L.size();) {
            const int n = int(std::min<size_t>(size_t(block), L.size() - at));
            float* io[2] = {L.data() + at, R.data() + at};
            const float* in[2] = {io[0], io[1]};
            mpc::ProcessContext c; c.inputs = in; c.outputs = io; c.numInputs = c.numOutputs = 2; c.numFrames = n; c.sampleRate = FS;
            c.transport.valid = c.transport.tempoValid = c.transport.ppqValid = true; c.transport.playing = playing; c.transport.bpm = bpm; c.transport.ppqPos = ppq;
            p->process(c);
            at += size_t(n); if (playing) ppq += n * bpm / 60.0 / FS;
        }
    }
};

static Buf sine(double hz, double amp, int n) { Buf b(n); for (int i = 0; i < n; ++i) b[i] = float(amp * std::sin(TAU * hz * i / FS)); return b; }
static Buf noise(double amp, int n, uint32_t seed = 7) { Rng r; r.s = seed; Buf b(n); for (auto& x : b) x = float(amp) * r.next(); return b; }
static Buf music(int n) {
    Buf b(n); Rng r;
    for (int i = 0; i < n; ++i) {
        const double t = i / FS, beat = std::fmod(t, 0.5);
        const double kick = std::sin(TAU * (50 + 90 * std::exp(-beat * 30)) * beat) * std::exp(-beat * 9);
        const double keys = 0.3 * std::sin(TAU * 220 * t) + 0.2 * std::sin(TAU * 277.2 * t) + 0.15 * std::sin(TAU * 330 * t);
        const double hat = r.next() * std::exp(-std::fmod(t + 0.25, 0.5) * 40) * 0.25;
        b[i] = float(0.3 * (kick + 0.6 * keys + hat));
    }
    return b;
}
static double rms(const Buf& b, size_t from = 0) { double s = 0; for (size_t i = from; i < b.size(); ++i) s += double(b[i]) * b[i]; return std::sqrt(s / double(b.size() - from)); }
static double db(double x) { return 20 * std::log10(x + 1e-12); }
static double peak(const Buf& b, size_t from = 0) { double m = 0; for (size_t i = from; i < b.size(); ++i) m = std::max(m, double(std::fabs(b[i]))); return m; }
// amplitude of one frequency (Blackman-Harris window)
static double tone(const Buf& b, size_t from, int n, double hz) {
    double re = 0, im = 0, ws = 0;
    for (int i = 0; i < n; ++i) {
        const double x = TAU * i / n, w = 0.35875 - 0.48829 * std::cos(x) + 0.14128 * std::cos(2 * x) - 0.01168 * std::cos(3 * x);
        re += b[from + i] * w * std::cos(TAU * hz * i / FS); im += b[from + i] * w * std::sin(TAU * hz * i / FS); ws += w;
    }
    return 2 * std::sqrt(re * re + im * im) / ws;
}
static void flat(Plug& q) { q.set(kCircuit, 0); q.set(kDrive, 0); q.set(kFilterOn, 0); }

static void circuits() {
    std::printf("-- circuits: 1 kHz at -12 dBFS. H2..H6 in dB under the fundamental, THD %%, level re input\n");
    double sig[kCircuits][12] = {};
    for (int k = 0; k < kCircuits; ++k) {
        int j = 0;
        for (int drive : {0, 64, 127}) {
            Plug q; q.set(kCircuit, float(k)); q.set(kDrive, float(drive));
            Buf L = sine(1000, 0.25, 40000), R = L; q.run(L, R);
            const double f = tone(L, 20000, 16384, 1000); double h[7], sum = 0;
            for (int n = 2; n <= 12; ++n) { const double a = tone(L, 20000, 16384, 1000.0 * n); sum += a * a; if (n <= 6) h[n] = a; }
            const double thd = 100 * std::sqrt(sum) / f;
            std::printf("%-10s drive %3d: %6.1f %6.1f %6.1f %6.1f %6.1f  THD %6.2f  level %+5.1f dB\n", kCircuitName[k], drive,
                        db(h[2] / f), db(h[3] / f), db(h[4] / f), db(h[5] / f), db(h[6] / f), thd, db(rms(L, 20000) / (0.25 / std::sqrt(2.0))));
            for (int n = 2; n <= 5; ++n) sig[k][j * 4 + n - 2] = std::max(-70.0, db(h[n] / f));
            ++j;
            CHECK(thd > 0.05, "%s drive %d is clean (THD %.3f)", kCircuitName[k], drive, thd);
            CHECK(std::fabs(db(rms(L, 20000) / (0.25 / std::sqrt(2.0)))) < 6, "%s drive %d level", kCircuitName[k], drive);
        }
    }
    double closest = 1e9; int a = 0, b = 0;
    for (int i = 0; i < kCircuits; ++i)
        for (int j = i + 1; j < kCircuits; ++j) {
            double d = 0; for (int n = 0; n < 12; ++n) d += std::pow(sig[i][n] - sig[j][n], 2);
            d = std::sqrt(d / 12); if (d < closest) { closest = d; a = i; b = j; }
        }
    std::printf("closest pair: %s / %s, %.1f dB rms over H2..H5\n", kCircuitName[a], kCircuitName[b], closest);
    CHECK(closest > 4.0, "two circuits sound alike (%.1f dB)", closest);
}

static void aliasing() {
    std::printf("-- aliasing: 5 kHz at -6 dBFS, drive 127 (non-harmonic energy re the whole output)\n");
    for (int os = 0; os < 2; ++os) {
        std::printf("  %s:", os ? "4x" : "2x");
        for (int k = 0; k < kCircuits; ++k) {
            Plug q; q.set(kCircuit, float(k)); q.set(kDrive, 127); q.set(kQuality, float(os)); q.set(kFilterOn, 0);
            const double hz = 4999.0;
            Buf L = sine(hz, 0.5, 40000), R = L; q.run(L, R);
            double total = 0, mean = 0; for (int i = 16000; i < 32384; ++i) mean += L[i]; mean /= 16384;
            for (int i = 16000; i < 32384; ++i) total += std::pow(L[i] - mean, 2); total /= 16384;
            // the audible aliases: probe the frequencies the folded harmonics land on, under 16 kHz
            double al = 0;
            for (int n = 5; n <= 40; ++n) { double f = std::fmod(n * hz, FS); if (f > FS / 2) f = FS - f; if (f < 16000 && f > 100) { const double v = tone(L, 16000, 16384, f); al += v * v / 2; } }
            std::printf(" %s %.1f", kCircuitName[k], 10 * std::log10(al / total + 1e-12));
            CHECK(10 * std::log10(al / total + 1e-12) < -35, "%s aliases at %s", kCircuitName[k], os ? "4x" : "2x");
        }
        std::printf(" dB\n");
    }
}

static double gainAt(int type, float freqKnob, float reso, double hz) {
    Plug q; q.set(kCircuit, 0); q.set(kDrive, 0); q.set(kType, float(type)); q.set(kFreq, freqKnob); q.set(kReso, reso); q.set(kFilterOn, 1);
    Plug w; flat(w);
    Buf L = sine(hz, 0.02, 30000), R = L, L2 = L, R2 = L; q.run(L, R); w.run(L2, R2);
    return db(tone(L, 12000, 16384, hz) / tone(L2, 12000, 16384, hz));
}
static void filters() {
    std::printf("-- filter (knob 72 = about 1 kHz): gain at 125, 250, 1k, 4k, 8k with Resonance 0; at cutoff with Resonance 127\n");
    static const char* n[7] = {"LP2", "LP1", "BP", "HP1", "HP2", "Notch", "Peak"};
    const float k = 71.9f;
    double at[7][5], top[7];
    for (int t = 0; t < 7; ++t) {
        const double f[5] = {125, 250, 1000, 4000, 8000};
        for (int i = 0; i < 5; ++i) at[t][i] = gainAt(t, k, 0, f[i]);
        top[t] = gainAt(t, k, 127, 1000);
        std::printf("  %-6s %6.1f %6.1f %6.1f %6.1f %6.1f   res %+6.1f\n", n[t], at[t][0], at[t][1], at[t][2], at[t][3], at[t][4], top[t]);
    }
    CHECK(at[0][3] - at[0][4] > 9 && at[0][3] - at[0][4] < 17, "LP2 slope");
    CHECK(at[1][3] - at[1][4] > 4 && at[1][3] - at[1][4] < 9, "LP1 slope");
    CHECK(at[4][0] < at[4][1] - 9, "HP2 slope"); CHECK(at[3][0] < at[3][1] - 4 && at[3][0] > at[3][1] - 9, "HP1 slope");
    CHECK(at[2][2] > at[2][0] + 8 && at[2][2] > at[2][4] + 8, "BP shape");
    CHECK(at[5][2] < -20, "notch depth");
    CHECK(top[6] > 8 && top[0] > 8 && top[0] < 20, "resonance peak");
}

static void eq() {
    std::printf("-- equaliser per circuit: gain at 40 Hz (Low -64 / +63) and at 12 kHz (High -64 / +63)\n");
    for (int c = 0; c < kCircuits; ++c) {
        auto g = [c](int p, float v, double hz) {
            Plug a, b; for (Plug* q : {&a, &b}) { q->set(kCircuit, float(c)); q->set(kDrive, 0); q->set(kFilterOn, 0); }
            a.set(p, v);
            Buf L = sine(hz, 0.01, 30000), R = L, L2 = L, R2 = L; a.run(L, R); b.run(L2, R2);
            return db(tone(L, 12000, 16384, hz) / tone(L2, 12000, 16384, hz));
        };
        const double a = g(kEqLo, -64, 40), b = g(kEqLo, 63, 40), d = g(kEqHi, -64, 12000), e = g(kEqHi, 63, 12000);
        std::printf("  %-10s low %+5.1f %+5.1f   high %+5.1f %+5.1f\n", kCircuitName[c], a, b, d, e);
        CHECK(b > 6 && a < -6 && e > 6 && d < -6, "%s EQ range", kCircuitName[c]);
    }
}

static void exactness() {
    { Plug q; q.set(kActive, 0); q.set(kDrive, 127); Buf L = music(20000), R = noise(0.3, 20000), a = L, b = R; q.run(L, R);
      CHECK(L == a && R == b, "bypass is not bit exact"); }
    { Plug q, w; q.set(kBStarve, 1); q.set(kBLeak, 1); q.set(kBHum, 1); q.set(kBJoint, 1); q.set(kBSample, 1); q.set(kBHeat, 1); q.set(kBDiode, 2);
      Buf L = music(40000), R = L, L2 = L, R2 = L; q.run(L, R); w.run(L2, R2);
      CHECK(L == L2 && R == R2, "Bend off is not bit identical"); }
    for (int os = 0; os < 2; ++os) {
        Plug q; q.set(kMix, 0); q.set(kDrive, 100); q.set(kQuality, float(os));
        Buf L = music(20000), R = L, a = L; q.run(L, R);
        double e = 0; for (size_t i = 100; i < L.size(); ++i) e = std::max(e, double(std::fabs(L[i] - a[i - kLatency])));
        CHECK(e < 1e-6, "mix 0 is not the input delayed %d (%g)", kLatency, e);
        // the wet path's own delay: clean circuit, small click
        Plug w; flat(w); w.set(kQuality, float(os)); Buf c(4000, 0.0f), c2; c[1000] = 0.02f; c2 = c; w.run(c, c2);
        int at = 0; for (int i = 0; i < 4000; ++i) if (std::fabs(c[i]) > std::fabs(c[at])) at = i;
        std::printf("-- %s wet path peak %d samples late, dry %d\n", os ? "4x" : "2x", at - 1000, kLatency);
        CHECK(std::abs(at - 1000 - kLatency) <= 4, "dry and wet are not aligned (%d)", at - 1000);
    }
}

static void dynamics() {
    std::printf("-- compressor, 4:1 at -24 dB, makeup 0: input dB -> gain dB\n ");
    for (double in : {-36.0, -24.0, -12.0, -6.0}) {
        Plug q, w; for (Plug* p : {&q, &w}) { flat(*p); p->set(kCompThr, -24); p->set(kCompGain, 0); p->set(kCompRatio, 3); p->set(kCompAtk, 40); p->set(kCompRel, 90); }
        q.set(kCompOn, 1);
        Buf L = sine(1000, std::pow(10, in / 20), 60000), R = L, L2 = L, R2 = L; q.run(L, R); w.run(L2, R2);
        const double g = db(rms(L, 40000) / rms(L2, 40000)), lvl = db(peak(L2, 40000));
        const double over = lvl + 24, want = over > 3 ? -over * 0.75 : 0;
        std::printf(" %.0f:%+.1f (ideal %+.1f)", lvl, g, want);
        if (over > 4 || over < -4) CHECK(std::fabs(g - want) < 1.5, "comp curve at %.0f: %.1f, want %.1f", lvl, g, want);
    }
    std::printf("\n   attack knob 0..127 = %.1f..%.0f ms, release %.0f..%.0f ms\n", Comp::attackSeconds(0) * 1000, Comp::attackSeconds(127) * 1000, Comp::releaseSeconds(0) * 1000, Comp::releaseSeconds(127) * 1000);
    std::printf("-- gate (threshold knob 64 = %.0f dBFS)\n", -72.0 + 64 / 127.0 * 66);
    { Plug q, w; flat(q); flat(w); q.set(kGateThr, 64); q.set(kGateHold, 0); q.set(kGateRel, 20);
      for (double in : {-60.0, -50.0, -30.0, -12.0}) {
          Buf L = sine(500, std::pow(10, in / 20), 44100), R = L, L2 = L, R2 = L; q.run(L, R); w.run(L2, R2);
          const double g = db(rms(L, 30000) / rms(L2, 30000));
          std::printf("   in %+.0f: %+.1f dB\n", in, g);
          if (in < -42) CHECK(g < -40, "gate open below threshold"); if (in > -36) CHECK(std::fabs(g) < 0.1, "gate shuts above threshold");
      }
      Buf L = sine(500, 0.2, 22050), R = L; q.run(L, R); Buf s(44100, 0.0001f), s2 = s; q.run(s, s2);
      size_t i = 100; while (i < s.size() && std::fabs(s[i]) > 0.00001f) ++i;
      std::printf("   closes 20 dB in %.0f ms (release knob 20, hold 0)\n", 1000.0 * i / FS);
      CHECK(i > 200 && i < 20000, "gate release time");
      Buf o = sine(500, 0.2, 2000), o2 = o; q.run(o, o2); CHECK(peak(o, 200) > 0.15, "gate opens too slowly"); }
    { // Hold keeps the gate open for that long after the signal drops (knob 127 = 1.5 s)
      auto after = [](float hold) { Plug q; flat(q); q.set(kGateThr, 64); q.set(kGateHold, hold); q.set(kGateRel, 20);
          Buf a = sine(500, 0.2, int(FS / 2)), a2 = a; q.run(a, a2); Buf b = sine(500, 0.002, int(FS)), b2 = b; q.run(b, b2);
          return db(rms(Buf(b.begin() + int(FS * 0.6), b.end()))); };
      const double open = after(127), shut = after(0);
      std::printf("   0.6 s after the signal drops: %.0f dBFS with hold 127, %.0f dBFS with hold 0\n", open, shut);
      CHECK(open > shut + 20, "gate hold does nothing"); }
}

static void timing() {
    std::printf("-- delay: 8/128 at three tempos (error in samples)\n ");
    for (double bpm : {70.0, 100.0, 174.0}) {
        Plug q; flat(q); q.bpm = bpm; q.set(kDelOn, 1); q.set(kDelTime, 7); q.set(kDelMix, 127); q.set(kDelFeed, 0); q.set(kDelHpf, 0); q.set(kDelLpf, 127);
        const int want = int(8 / 128.0 * 240.0 / bpm * FS + 0.5);
        Buf L(want + 8000, 0.0f), R; L[1000] = 0.5f; R = L; q.run(L, R);
        int at = 0; for (int i = 0; i < int(L.size()); ++i) if (std::fabs(L[i]) > std::fabs(L[at])) at = i;
        const int err = at - 1000 - kLatency - want;
        std::printf(" %.0f BPM: %+d", bpm, err);
        CHECK(std::abs(err) <= 4, "delay time at %.0f: %d", bpm, err);
    }
    std::printf("\n-- LFO 1 speed 32, multiplier BPM x4 (one turn a bar):\n ");
    for (double bpm : {90.0, 140.0}) {
        for (int playing = 0; playing < 2; ++playing) {
            Plug q; flat(q); q.bpm = bpm; q.playing = playing; q.set(kL1Speed, 32); q.set(kL1Mult, 2); q.set(kL1Wave, 2); q.set(kL1Dest1, 9); q.set(kL1Dep1, 32);
            const int n = int(FS * 240 / bpm * 6);
            Buf L = sine(1000, 0.1, n), R = L; q.run(L, R);
            std::vector<int> ups; double prev = 1;
            for (int i = 0; i + 1024 < n; i += 512) { const double v = rms(Buf(L.begin() + i, L.begin() + i + 1024)); if (v > 0.07 && prev <= 0.07) ups.push_back(i); prev = v; }
            CHECK(ups.size() >= 4, "LFO does not turn (%d)", int(ups.size()));
            if (ups.size() >= 4) {
                const double sec = double(ups.back() - ups[1]) / double(ups.size() - 2) / FS;
                std::printf(" %.0f BPM %s: %.3f s (bar %.3f)", bpm, playing ? "playing" : "stopped", sec, 240 / bpm);
                CHECK(std::fabs(sec - 240 / bpm) < 0.02, "LFO rate");
            }
        }
    }
    std::printf("\n");
}

static double jump(const Buf& b, size_t from = 200) { double m = 0; for (size_t i = from + 2; i < b.size(); ++i) m = std::max(m, double(std::fabs(b[i] - 2 * b[i - 1] + b[i - 2]))); return m; }
static void clicks() {
    // every parameter moved while a low sine plays: the worst second difference against the two settled sounds.
    // Bits Depth is left out of the verdict: a two-bit staircase has edges by nature (the knob itself glides).
    Kilnz probe;
    int bad = 0; double worst = 0; int worstP = 0;
    for (int p = 0; p < kCount; ++p) {
        Plug q; q.set(kDrive, 20); q.set(kFreq, 100);
        for (int on : {kBitsOn, kWarbOn, kCompOn, kChoOn, kDelOn, kRevOn}) if (p > on && p < on + 9) q.set(on, 1);
        const float lo = probe.get(p);
        float hi = lo;
        { Kilnz t; t.setNormalised(p, t.get(p) == 0 ? 1.0f : 0.0f); hi = t.get(p); t.setNormalised(p, 1.0f); if (t.get(p) != lo) hi = t.get(p); else { t.setNormalised(p, 0.0f); hi = t.get(p); } }
        const Buf all = sine(110, 0.2, 8192 * 4);                            // one unbroken tone
        auto part = [&](int k) { return Buf(all.begin() + 8192 * k, all.begin() + 8192 * (k + 1)); };
        Buf a = part(0), a2 = a; q.run(a, a2);
        Buf before = part(1), b2 = before; q.run(before, b2);
        q.set(p, hi);
        Buf move = part(2), m2 = move; q.run(move, m2);
        Buf after = part(3), c2 = after; q.run(after, c2);
        // join so that the step between the runs is measured too
        Buf j(before.end() - 64, before.end()); j.insert(j.end(), move.begin(), move.end());
        const double base = std::max(jump(before, 4096), jump(after, 4096)) + 0.004, d = jump(j, 0);
        if (d / base > worst) { worst = d / base; worstP = p; }
        if (d > base * 4 && p != kBitsDepth) { ++bad; std::printf("  click: param %d (%.3f -> %.3f): %.4f against %.4f\n", p, lo, hi, d, base); }
    }
    std::printf("-- parameter moves: worst ratio %.1f (param %d), %d over 4x\n", worst, worstP, bad);
    CHECK(bad == 0, "%d parameters click", bad);
}

static void stability() {
    { Plug q; q.set(kDrive, 127); q.set(kCircuit, 6); q.set(kReso, 127); q.set(kFreq, 60); q.set(kDirt, 127);
      q.set(kDelOn, 1); q.set(kDelFeed, 127); q.set(kDelMix, 100); q.set(kDelHpf, 0); q.set(kDelLpf, 127); q.set(kRevOn, 1); q.set(kRevDecay, 127); q.set(kRevMix, 90); q.set(kRevGain, 127);
      q.set(kBend, 1); q.set(kBLeak, 1); q.set(kBHeat, 1); q.set(kEqLo, 63); q.set(kEqHi, 63); q.set(kLevel, 127); q.set(kVolume, 12);
      double pk = 0;
      for (int s = 0; s < 60; ++s) { Buf L = s < 20 ? noise(0.8, int(FS), 5 + s) : sine(55, 0.9, int(FS)), R = L; q.run(L, R, 256); pk = std::max({pk, peak(L), peak(R)}); for (float x : L) if (!std::isfinite(x)) { pk = 99; break; } }
      std::printf("-- 60 s with every feedback path up: peak %.3f\n", pk); CHECK(pk <= 0.896, "runs away"); }
    { Plug q; for (int on : {kBitsOn, kWarbOn, kCompOn, kChoOn, kDelOn, kRevOn}) q.set(on, 1); q.set(kBassMode, 2); q.set(kWarbNoise, 127);
      Buf L(44100 * 4, 0.0f), R = L; q.run(L, R); CHECK(peak(L) < 1e-4 && peak(R) < 1e-4, "noise from silence %g", peak(L)); }
    { Plug q; q.set(kRevOn, 1); q.set(kRevDecay, 64); q.set(kRevMix, 127); flat(q); q.set(kRevLpf, 127); q.set(kRevHpf, 0); q.set(kRevGain, 127);
      Buf L(int(FS * 6), 0.0f), R = L; Rng r; for (int i = 0; i < 4000; ++i) L[i] = R[i] = 0.3f * r.next(); q.run(L, R);
      auto at = [&](double s) { Buf w(L.begin() + int(s * FS), L.begin() + int((s + 0.25) * FS)); return db(rms(w)); };
      const double rt = 60 * 1.5 / (at(0.5) - at(2.0));
      std::printf("-- reverb decay knob 64: %.1f s measured, %.1f s on the screen\n", rt, Reverb::rt60(64)); CHECK(std::fabs(rt / Reverb::rt60(64) - 1) < 0.25, "reverb time"); }
    { Plug a, b, c; Buf n(20000); for (size_t i = 0; i < n.size(); ++i) n[i] = i % 977 == 0 ? std::nanf("") : i % 1301 == 0 ? 1e30f : 0.2f; Buf R = n; a.run(n, R);
      for (float x : n) if (!std::isfinite(x)) { CHECK(false, "NaN gets through"); break; }
      Buf t = sine(440, 0.3, 8000), t2 = t; a.run(t, t2); CHECK(rms(t, 4000) > 0.05, "stuck after NaN"); }
}

static void blocksAndRates() {
    auto go = [](int block) { Plug q; q.playing = false; for (int on : {kWarbOn, kCompOn, kChoOn, kDelOn, kRevOn, kBitsOn}) q.set(on, 1); q.set(kEnvDest1, 1); q.set(kEnvDep1, 40); q.set(kL1Dest1, 1); q.set(kL1Dep1, 30); q.set(kBend, 1); q.set(kBJoint, 0.5f);
        Buf L = music(44100), R = L; q.run(L, R, block); L.insert(L.end(), R.begin(), R.end()); return L; };
    const Buf ref = go(128);
    for (int b : {1, 7, 61, 512}) { const Buf o = go(b); double e = 0; for (size_t i = 0; i < o.size(); ++i) e = std::max(e, double(std::fabs(o[i] - ref[i])));
        CHECK(e < 1e-4, "block size %d changes the sound (%g)", b, e); }
    std::printf("-- rates: level of the music loop through Init and through a drive + delay + reverb setting\n ");
    double l[3][2]; int i = 0;
    for (double fs : {44100.0, 48000.0, 96000.0}) {
        FS = fs;
        for (int s = 0; s < 2; ++s) { Plug q; if (s) { q.set(kCircuit, 4); q.set(kDrive, 100); q.set(kDelOn, 1); q.set(kRevOn, 1); q.set(kFreq, 90); }
            Buf L = music(int(fs * 3)), R = L; const double in = rms(L, size_t(fs)); q.run(L, R); l[i][s] = db(rms(L, size_t(fs)) / in); }
        std::printf(" %.0f: %+.2f %+.2f dB", fs, l[i][0], l[i][1]); ++i;
    }
    std::printf("\n"); FS = 44100;
    for (int s = 0; s < 2; ++s) CHECK(std::fabs(l[0][s] - l[2][s]) < 1.0 && std::fabs(l[0][s] - l[1][s]) < 0.6, "rates differ");
}

// Loudness as tools/level_check.cpp of the handbook measures it: BS.1770 K-weighting on its pluck and pad, at 44.1 kHz,
// after the first second. An unweighted RMS on a kick-heavy loop is mostly the 50 Hz kick, so it reads every band-pass
// or high-pass program several dB low, which no ear hears as that much.
static double loud(const Buf& x) {
    double b[2][3], a[2][2];
    { const double K = std::tan(TAU / 2 * 1681.974450955533 / FS), Q = 0.7071752369554196, Vh = std::pow(10.0, 3.999843853973347 / 20), Vb = std::pow(Vh, 0.4996667741545416), a0 = 1 + K / Q + K * K;
      b[0][0] = (Vh + Vb * K / Q + K * K) / a0; b[0][1] = 2 * (K * K - Vh) / a0; b[0][2] = (Vh - Vb * K / Q + K * K) / a0; a[0][0] = 2 * (K * K - 1) / a0; a[0][1] = (1 - K / Q + K * K) / a0; }
    { const double K = std::tan(TAU / 2 * 38.13547087602444 / FS), Q = 0.5003270373238773, a0 = 1 + K / Q + K * K;
      b[1][0] = 1; b[1][1] = -2; b[1][2] = 1; a[1][0] = 2 * (K * K - 1) / a0; a[1][1] = (1 - K / Q + K * K) / a0; }
    double z[2][2] = {}, s = 0; size_t n = 0;
    for (size_t i = 0; i < x.size(); ++i) {
        double v = x[i];
        for (int k = 0; k < 2; ++k) { const double y = b[k][0] * v + z[k][0]; z[k][0] = b[k][1] * v - a[k][0] * y + z[k][1]; z[k][1] = b[k][2] * v - a[k][1] * y; v = y; }
        if (i >= size_t(FS)) { s += v * v; ++n; }
    }
    return 10 * std::log10(s / double(n) + 1e-20);
}
static Buf house(bool pad, int n) {
    const double notes[4] = {110.0, 146.83, 164.81, 98.0};
    Buf x(n);
    for (int i = 0; i < n; ++i) {
        const double t = i / FS;
        if (pad) { double s = 0; for (double f : {220.0, 277.18, 329.63}) s += 2 * std::fmod(t * f, 1.0) - 1; x[i] = float(0.18 * s); }
        else { const int k = int(t / 0.5); const double tt = t - k * 0.5; x[i] = float(0.5 * (2 * std::fmod(tt * notes[k % 4], 1.0) - 1) * std::exp(-tt / 0.12)); }
    }
    return x;
}
static void programs() {
    Kilnz probe; const int n = int(sizeof kPrograms / sizeof kPrograms[0]);
    std::vector<float> def; for (int i = 0; i < probe.numParams(); ++i) def.push_back(probe.get(i));
    double lo = 99, hi = -99, pk = 0; const char* lon = ""; const char* hin = "";
    for (int k = 0; k < n; ++k) {
        const std::vector<float> v = programValues(kPrograms[k], def);
        for (int pad = 0; pad < 2; ++pad) {
            Plug q; for (int i = 0; i < int(v.size()); ++i) q.set(i, v[i]);
            Buf L = house(pad != 0, int(FS * 8)), R = L; const double in = loud(L); q.run(L, R);
            const double g = loud(L) - in;
            if (g < lo) { lo = g; lon = kPrograms[k].name; } if (g > hi) { hi = g; hin = kPrograms[k].name; }
            pk = std::max(pk, peak(L));
            CHECK(g >= -5 && g <= 4, "program %s level %+.1f on the %s", kPrograms[k].name, g, pad ? "pad" : "pluck");
            CHECK(peak(L) < 0.9, "program %s peak %.2f", kPrograms[k].name, peak(L));
        }
    }
    std::printf("-- %d programs (limit -5 .. +4 dB): level %+.1f (%s) .. %+.1f (%s) dB, peak %.2f\n", n, lo, lon, hi, hin, pk);
}

static void cpu() {
    std::printf("-- CPU, share of one core of this PC, 128-sample blocks, 10 s of audio\n");
    auto go = [](const char* name, int quality, bool all) {
        Plug q; q.set(kQuality, float(quality));
        if (all) { for (int on : {kBitsOn, kWarbOn, kCompOn, kChoOn, kDelOn, kRevOn}) q.set(on, 1); q.set(kBassMode, 2); q.set(kWarbNoise, 60); q.set(kDirt, 60); q.set(kCircuit, 1); q.set(kGateThr, 30); q.set(kEqLo, 20); q.set(kEqHi, 20); q.set(kReso, 60); q.set(kFreq, 90); q.set(kL1Dest1, 1); q.set(kL1Dep1, 40); q.set(kEnvDest1, 3); q.set(kEnvDep1, 30); q.set(kBend, 1); q.set(kBStarve, 0.4f); q.set(kBHum, 0.4f); }
        Buf L = music(int(FS * 10)), R = L;
        double best = 1e9;
        for (int rep = 0; rep < 3; ++rep) { Buf a = L, b = R; const auto t0 = std::chrono::steady_clock::now(); q.run(a, b); best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count()); }
        std::printf("   %-28s %.2f %%\n", name, best * 10);
        return best * 10;
    };
    go("Init (Heat only), 2x", 0, false); const double all = go("everything on, 2x", 0, true); go("everything on, 4x (HQ)", 1, true);
    CHECK(all < 6.0, "too much CPU: %.1f %%", all);
}

// Five demo renders (build/demos/*.wav) with their numbers: peak, RMS and where the energy sits.
static void demos() {
    Kilnz probe; std::vector<float> def; for (int i = 0; i < probe.numParams(); ++i) def.push_back(probe.get(i));
    std::printf("-- demo WAVs in build/demos: peak, RMS, share of energy under 200 Hz / 200-2k / over 2k\n");
    for (const char* want : {"Init", "Drum Glue", "Bass Growl", "Dub Throw", "Bent: Loose Wire"})
        for (const Program& pr : kPrograms) {
            if (std::strcmp(pr.name, want)) continue;
            Plug q; const std::vector<float> v = programValues(pr, def); for (int i = 0; i < int(v.size()); ++i) q.set(i, v[i]);
            Buf L = music(int(FS * 6)), R = L; q.run(L, R);
            double e[3] = {0, 0, 0}, lo = 0, mid = 0; const double a = 1 - std::exp(-TAU * 200 / FS), b = 1 - std::exp(-TAU * 2000 / FS);
            for (float x : L) { lo += a * (x - lo); mid += b * (x - mid); e[0] += lo * lo; e[1] += (mid - lo) * (mid - lo); e[2] += (x - mid) * (x - mid); }
            const double t = e[0] + e[1] + e[2];
            std::printf("   %-18s peak %.2f  rms %5.1f dBFS  %2.0f / %2.0f / %2.0f %%\n", want, std::max(peak(L), peak(R)), db(rms(L)), 100 * e[0] / t, 100 * e[1] / t, 100 * e[2] / t);
            std::string name = want; for (char& c : name) if (c == ' ' || c == ':') c = '_';
            FILE* f = std::fopen(("build/demos/" + name + ".wav").c_str(), "wb");
            if (!f) continue;
            auto u32 = [f](uint32_t x) { std::fwrite(&x, 4, 1, f); }; auto u16 = [f](uint16_t x) { std::fwrite(&x, 2, 1, f); };
            const uint32_t bytes = uint32_t(L.size()) * 4;
            std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f); u32(16); u16(1); u16(2); u32(uint32_t(FS)); u32(uint32_t(FS) * 4); u16(4); u16(16);
            std::fwrite("data", 1, 4, f); u32(bytes);
            for (size_t i = 0; i < L.size(); ++i) { u16(uint16_t(int16_t(clampf(L[i], -1, 1) * 32767))); u16(uint16_t(int16_t(clampf(R[i], -1, 1) * 32767))); }
            std::fclose(f);
        }
}

int main() {
    if (std::getenv("KZ_ALIAS")) { circuits(); aliasing(); return 0; }
    circuits(); aliasing(); filters(); eq(); exactness(); dynamics(); timing(); clicks(); stability(); blocksAndRates(); programs(); cpu(); demos();
    std::printf(fails ? "%d FAILED\n" : "all tests passed\n", fails);
    return fails ? 1 : 0;
}
