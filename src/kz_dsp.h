// kz_dsp.h - small building blocks for Kilnz. Nothing here allocates after construction.
// SPDX-License-Identifier: MIT
#ifndef KZ_DSP_H
#define KZ_DSP_H
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace kz {

constexpr float kPi = 3.14159265358979f;
inline float clampf(float v, float a, float b) { return v > a ? (v < b ? v : b) : a; }   // NaN gives a
inline float db2lin(float db) { return std::pow(10.0f, db * 0.05f); }                    // control rate only
// tanh as a rational curve, smooth to +-1 at |x| = 3
inline float soft(float x) { x = clampf(x, -3.0f, 3.0f); return x * (27.0f + x * x) / (27.0f + 9.0f * x * x); }
inline float cubic(float x) { x = clampf(x, -1.0f, 1.0f); return 1.5f * x - 0.5f * x * x * x; }
inline float diode(float x) { const float x2 = x * x; return x / std::sqrt(std::sqrt(1.0f + x2 * x2)); }
// ---- antiderivative anti-aliasing (first order) ----------------------------------------------------------------
// A clipper's output is averaged over the straight line from the last input to this one: (F(x) - F(x1)) / (x - x1),
// F being the curve's antiderivative. That takes about 15 dB off the harmonics that would fold back.
// Curves with no cheap antiderivative are tabulated once, before any audio.
struct Table {
    static constexpr int N = 1024;
    float f[N + 2], F[N + 2], R = 1, h = 1, inv = 1;
    template <class Fn> Table(Fn fn, float range) : R(range), h(2 * range / N), inv(N / (2 * range)) {
        for (int i = 0; i <= N + 1; ++i) f[i] = float(fn(-double(R) + i * double(h)));
        double a = 0; F[N / 2] = 0;
        for (int i = N / 2; i <= N; ++i) { F[i] = float(a); const double x = i * double(h) - R; a += (fn(x) + 4 * fn(x + h * 0.5) + fn(x + h)) * h / 6; }
        a = 0;
        for (int i = N / 2 - 1; i >= 0; --i) { const double x = i * double(h) - R; a -= (fn(x) + 4 * fn(x + h * 0.5) + fn(x + h)) * h / 6; F[i] = float(a); }
        F[N + 1] = F[N];
    }
    float anti(float x) const {                  // past the range the curve is flat, so F goes on in a straight line
        if (x >= R) return F[N] + (x - R) * f[N];
        if (x <= -R) return F[0] + (x + R) * f[0];
        const float p = (x + R) * inv; const int i = std::min(N - 1, int(p)); const float t = p - float(i);
        return F[i] + h * t * (f[i] + 0.5f * t * (f[i + 1] - f[i]));
    }
};
inline const Table& softTable() { static const Table t([](double x) { return x >= 3 ? 1.0 : x <= -3 ? -1.0 : x * (27 + x * x) / (27 + 9 * x * x); }, 3.0f); return t; }
inline const Table& diodeTable() { static const Table t([](double x) { return x / std::sqrt(std::sqrt(1 + x * x * x * x)); }, 8.0f); return t; }
inline const Table& ghostTable() { static const Table t([](double y) { return std::sqrt(y * y + 0.02) - 0.14142135623730953; }, 2.0f); return t; }
inline float softF(float x) { return softTable().anti(x); }
inline float diodeF(float x) { return diodeTable().anti(x); }
inline float clampF(float x) { const float m = std::fabs(x); return m < 1 ? 0.5f * x * x : m - 0.5f; }
inline float cubicF(float x) { const float m = std::fabs(x), x2 = x * x; return m < 1 ? x2 * (0.75f - 0.125f * x2) : m - 0.375f; }

struct Adaa {
    float x1 = 0, F1 = 0;
    bool fresh = true;               // the first sample has no line to average over (a biased stage does not start at 0)
    void clear() { x1 = F1 = 0; fresh = true; }
    template <class Fn, class An> float run(float x, Fn f, An F) {
        if (fresh) { fresh = false; x1 = x; F1 = F(x); return f(x); }
        const float d = x - x1, now = F(x);
        const float y = std::fabs(d) > 2e-3f ? (now - F1) / d : f(0.5f * (x + x1));
        x1 = x; F1 = now; return y;
    }
    float softc(float x) { return run(x, [](float z) { return soft(z); }, [](float z) { return softF(z); }); }
    float cub(float x) { return run(x, [](float z) { return cubic(z); }, [](float z) { return cubicF(z); }); }
    float clip1(float x) { return run(x, [](float z) { return clampf(z, -1.0f, 1.0f); }, [](float z) { return clampF(z); }); }
};

// log2 / 2^x from the float's bits, good to about 0.01 dB
inline float flog2(float x) {
    uint32_t i; std::memcpy(&i, &x, 4); const float e = float(int((i >> 23) & 255) - 128);
    i = (i & 0x007FFFFFu) | 0x3F800000u; float m; std::memcpy(&m, &i, 4);
    return e + (-0.34484843f * m + 2.02466578f) * m - 0.67487759f;
}
inline float fexp2(float x) {
    x = clampf(x, -60.0f, 60.0f); const int i = int(x + 64.0f) - 64; const float f = x - float(i);
    const float m = 1.0f + f * (0.6958f + f * (0.2251f + f * 0.0791f));
    uint32_t b = uint32_t(127 + i) << 23; float s; std::memcpy(&s, &b, 4); return s * m;
}
// sine of one turn (0..1), parabola with a correction: for LFOs
inline float sin01(float p) { p += 0.25f; p -= float(int(p)); if (p < 0) p += 1.0f; float x = p < 0.5f ? p * 4.0f - 1.0f : 3.0f - p * 4.0f; return x * (1.5708f - x * x * (0.6459f - 0.0752f * x * x)); }

struct Rng {
    uint32_t s = 0x1234567u;
    float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return float(int32_t(s)) * (1.0f / 2147483648.0f); }
};

struct Smooth {
    float v = 0, t = 0, a = 1;
    void time(float seconds, float sr) { a = 1.0f - std::exp(-1.0f / std::max(1.0f, seconds * sr)); }
    void snap(float x) { v = t = x; }
    float next() { if (v != t) { v += (t - v) * a; if (std::fabs(t - v) < 1e-5f) v = t; } return v; }
};

// a gain that follows its target a little each sample (about 3 ms)
struct Sm {
    float v = 0, t = 0;
    bool fresh = true;
    void to(float x) { t = x; if (fresh) { v = x; fresh = false; } }
    void restart() { fresh = true; }
    float next() { if (v != t) { v += (t - v) * 0.006f; if (std::fabs(t - v) < 1e-4f) v = t; } return v; }
};

inline float onePoleG(float hz, float sr) { return 1.0f - std::exp(-2.0f * kPi * clampf(hz, 1.0f, sr * 0.45f) / sr); }
inline float tptG(float hz, float sr) { return std::tan(kPi * clampf(hz, 5.0f, sr * 0.45f) / sr); }

// trapezoidal state-variable filter (Simper): v1 = band, v2 = low
struct Svf {
    float ic1 = 0, ic2 = 0;
    void clear() { ic1 = ic2 = 0; }
    void tick(float x, float g, float k, float& v1, float& v2) {
        const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2, v3 = x - ic2;
        v1 = a1 * ic1 + a2 * v3; v2 = ic2 + a2 * ic1 + a3 * v3; ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
    }
};

// shelves of the same filter; A = 10^(dB/40)
struct Shelf {
    float a1 = 1, a2 = 0, a3 = 0, m0 = 1, m1 = 0, m2 = 0, ic1[2] = {0, 0}, ic2[2] = {0, 0};
    float t_[6] = {1, 0, 0, 1, 0, 0}, d_[6] = {};
    int left = 0;
    // the coefficients glide to the new ones over `n` samples
    void glide() {
        if (left <= 0) return;
        float* c[6] = {&a1, &a2, &a3, &m0, &m1, &m2};
        if (--left == 0) for (int i = 0; i < 6; ++i) *c[i] = t_[i];
        else for (int i = 0; i < 6; ++i) *c[i] += d_[i];
    }
    void set(bool high, float hz, float db, float sr, int n = 1) {
        const float was[6] = {a1, a2, a3, m0, m1, m2};
        const float A = std::pow(10.0f, db / 40.0f), k = 1.414f, g = tptG(hz, sr) * (high ? std::sqrt(A) : 1.0f / std::sqrt(A));
        a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
        if (high) { m0 = A * A; m1 = k * (1 - A) * A; m2 = 1 - A * A; } else { m0 = 1; m1 = k * (A - 1); m2 = A * A - 1; }
        const float now[6] = {a1, a2, a3, m0, m1, m2};
        left = 0;              // the shelf always runs: at 0 dB it is exactly the input, and it never starts cold
        if (n > 1) {
            for (int i = 0; i < 6; ++i) { t_[i] = now[i]; d_[i] = (now[i] - was[i]) / float(n); }
            a1 = was[0]; a2 = was[1]; a3 = was[2]; m0 = was[3]; m1 = was[4]; m2 = was[5]; left = n;
        }
    }
    void clear() { ic1[0] = ic1[1] = ic2[0] = ic2[1] = 0; }
    float tick(int c, float x) {
        const float v3 = x - ic2[c], v1 = a1 * ic1[c] + a2 * v3, v2 = ic2[c] + a2 * ic1[c] + a3 * v3;
        ic1[c] = 2 * v1 - ic1[c]; ic2[c] = 2 * v2 - ic2[c];
        return m0 * x + m1 * v1 + m2 * v2;
    }
};

// ring buffer with a power-of-two size; `filled` lets a re-enabled effect ignore stale audio without clearing it
struct Line {
    std::vector<float> b;
    uint32_t mask = 0, w = 0, filled = 0;
    void alloc(uint32_t n) { uint32_t s = 16; while (s < n) s <<= 1; b.assign(s, 0.0f); mask = s - 1; w = filled = 0; }
    void restart() { filled = 0; }
    void push(float x) { b[w & mask] = x; ++w; if (filled < mask) ++filled; }
    float tap(uint32_t d) const { return d > filled || d == 0 ? 0.0f : b[(w - d) & mask]; }
    float read(float d) const { const uint32_t i = uint32_t(d); const float f = d - float(i); const float a = tap(i), c = tap(i + 1); return a + (c - a) * f; }
};

// ---- linear-phase half-band pair: up by two and down by two -----------------------------------------------------
// N = 4k + 3 taps, K = 2k + 2 non-zero side taps. Up then down delays by N - 1 samples of the higher rate.
template <int K>
struct HalfBand {
    float h[K];
    float up_[2 * K] = {}, dn_[2 * K] = {}, mid_[K] = {};
    int u = 0, d = 0, m = 0;
    HalfBand() {
        const int c = K - 1;                      // centre of the N = 2K - 1 tap filter
        double sum = 0;
        for (int j = 0; j < K; ++j) {
            const double n = 2.0 * j - c, w = 0.42 - 0.5 * std::cos(2 * 3.141592653589793 * (2 * j + 1) / (2.0 * K)) + 0.08 * std::cos(4 * 3.141592653589793 * (2 * j + 1) / (2.0 * K));
            h[j] = float(std::sin(3.141592653589793 * n / 2) / (3.141592653589793 * n) * w);
            sum += h[j];
        }
        for (int j = 0; j < K; ++j) h[j] = float(h[j] * 0.5 / sum);
    }
    void clear() { std::memset(up_, 0, sizeof up_); std::memset(dn_, 0, sizeof dn_); std::memset(mid_, 0, sizeof mid_); u = d = m = 0; }
    void up(float x, float* y) {
        up_[u] = up_[u + K] = x; u = u + 1 == K ? 0 : u + 1;
        const float* p = up_ + u;                 // oldest first
        float s = 0; for (int j = 0; j < K / 2; ++j) s += h[j] * (p[j] + p[K - 1 - j]);   // the taps mirror
        y[0] = 2.0f * s; y[1] = p[K - 1 - (K / 2 - 1)];
    }
    float down(const float* v) {
        dn_[d] = dn_[d + K] = v[0]; d = d + 1 == K ? 0 : d + 1;
        const float* p = dn_ + d;
        float s = 0; for (int j = 0; j < K / 2; ++j) s += h[j] * (p[j] + p[K - 1 - j]);
        // the centre tap sits on an odd sample, K - 1 high-rate samples back
        s += 0.5f * mid_[m]; mid_[m] = v[1]; m = m + 1 == K / 2 ? 0 : m + 1;
        return s;
    }
};

}  // namespace kz
#endif
