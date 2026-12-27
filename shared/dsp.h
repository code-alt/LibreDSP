// Small DSP building blocks shared by every LibreDSP plugin. No JUCE in here.
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

#include "pffft.h"

#if defined(_M_X64) || defined(__SSE2__)
 #include <emmintrin.h>
 #define LDSP_SSE 1
#elif defined(__ARM_NEON) || defined(__aarch64__)
 #include <arm_neon.h>
 #define LDSP_NEON 1
#endif

namespace ldsp
{
// Plugins are always handed audio in pieces of at most this many samples, so
// anything computed once per call is a control signal at 1.5 kHz or faster.
constexpr int kChunk = 32;
constexpr float kPi = 3.14159265358979f;
constexpr float kTau = 6.28318530717959f;

inline float fromDb (float d)              { return std::pow (10.0f, d * 0.05f); }
inline float toDb (float g)                { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }
inline float lerp (float a, float b, float t) { return a + (b - a) * t; }
inline float clamp01 (float x)             { return std::clamp (x, 0.0f, 1.0f); }
inline float smoothstep (float t)          { return t * t * (3.0f - 2.0f * t); }

// Fast-math builds may assume NaN never happens, so look at the bits instead.
inline bool isBad (float x) { return (std::bit_cast<uint32_t> (x) & 0x7f800000u) == 0x7f800000u; }

// Quick stand-ins for the maths library, for work done on every bin of a spectrum.
// Good to about five digits.
inline float fastLog2 (float x)   // x > 0
{
    const uint32_t b = std::bit_cast<uint32_t> (x);
    const float m = std::bit_cast<float> ((b & 0x7fffffu) | 0x3f800000u), t = (m - 1.0f) / (m + 1.0f), t2 = t * t;
    return (float) ((int) (b >> 23) - 127) + t * (2.8853900f + t2 * (0.9617967f + t2 * (0.5770780f + t2 * 0.4121986f)));
}
inline float fastExp (float x)
{
    const float y = std::clamp (x * 1.44269504f, -100.0f, 100.0f);
    const int i = (int) (y + (y < 0 ? -0.5f : 0.5f));
    const float z = (y - (float) i) * 0.693147181f;
    const float p = 1.0f + z * (1.0f + z * (0.5f + z * (0.166666667f + z * (0.0416666667f + z * 0.00833333333f))));
    return p * std::bit_cast<float> ((uint32_t) (i + 127) << 23);
}
inline void fastSinCos (float x, float& s, float& c)
{
    const float turns = x * 0.636619772f;
    const int q = (int) (turns + (turns < 0 ? -0.5f : 0.5f));
    const float r = (turns - (float) q) * 1.57079633f, r2 = r * r;
    const float a = r * (1.0f + r2 * (-0.166666667f + r2 * (0.00833333333f - r2 * 0.000198412698f)));
    const float b = 1.0f + r2 * (-0.5f + r2 * (0.0416666667f + r2 * (-0.00138888889f + r2 * 0.0000248015873f)));
    s = (q & 1) != 0 ? b : a;
    c = (q & 1) != 0 ? a : b;
    if ((q & 2) != 0) s = -s;
    if (((q + 1) & 2) != 0) c = -c;
}

// A smoothed control: one-pole towards the target, then a straight line across the chunk.
struct Ctl
{
    float y = 0, v = 0, inc = 0;
    bool fresh = true;
    void reset() { fresh = true; }
    void set (float target, float a, int n)
    {
        if (fresh) { y = v = target; inc = 0; fresh = false; return; }
        y += a * (target - y);
        inc = (y - v) / (float) n;
    }
    float next() { return v += inc; }
};

struct Rng
{
    uint32_t s = 0x9e3779b9u;
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni()     { return (float) (next() >> 8) * (1.0f / 16777216.0f); }
    float bi()      { return uni() * 2.0f - 1.0f; }
};

inline float hash01 (uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return (float) (x >> 8) * (1.0f / 16777216.0f);
}

// y = x / sqrt (1 + x^2), antialiased by integrating between samples. The usual
// divided difference collapses algebraically, so there is no 0/0 case to guard.
struct Sat
{
    float x1 = 0, s1 = 1;
    void reset() { x1 = 0; s1 = 1; }
    float tick (float x)
    {
        const float s = std::sqrt (1.0f + x * x);
        const float y = (x + x1) / (s + s1);
        x1 = x; s1 = s;
        return y;
    }
};

// Trapezoidal state-variable filter; safe to sweep every sample.
struct Svf
{
    float s1 = 0, s2 = 0, lp = 0, bp = 0, hp = 0;
    void reset() { *this = {}; }
    void tick (float x, float g, float k)
    {
        const float a = 1.0f / (1.0f + g * (g + k));
        hp = (x - (g + k) * s1 - s2) * a;
        bp = g * hp + s1;  s1 = g * hp + bp;
        lp = g * bp + s2;  s2 = g * bp + lp;
    }
    static float coef (float hz, double sr) { return std::tan (kPi * std::clamp (hz / (float) sr, 1.0e-5f, 0.47f)); }
};

struct OnePole
{
    float z = 0;
    float lp (float x, float a) { return z += a * (x - z); }
    float hp (float x, float a) { z += a * (x - z); return x - z; }
    static float coef (float hz, double sr) { return 1.0f - std::exp (-kTau * hz / (float) sr); }
};

struct Follower
{
    float e = 0;
    float tick (float x, float up, float down) { const float a = std::fabs (x); e += (a > e ? up : down) * (a - e); return e; }
    static float coef (float ms, double sr) { return 1.0f - std::exp (-1000.0f / (ms * (float) sr)); }
};

// Envelope scaled against its own recent loudness, so it reads 0..1 at any input level.
struct RelativeEnv
{
    float fast = 0, peak = 0;
    void reset() { fast = peak = 0; }
    float tick (float x, float up, float down, float peakDown)
    {
        const float a = std::fabs (x);
        fast += (a > fast ? up : down) * (a - fast);
        peak = std::max (fast, peak - peak * peakDown);
        return fast / (peak + 1.0e-3f);
    }
};

struct Ring
{
    std::vector<float> d;
    int mask = 0, w = 0;
    void prepare (int minSize) { d.assign (std::bit_ceil ((unsigned) std::max (minSize, 16)) + 0u, 0.0f); mask = (int) d.size() - 1; w = 0; }
    void clear()               { std::fill (d.begin(), d.end(), 0.0f); }
    void push (float x)        { w = (w + 1) & mask; d[(size_t) w] = x; }
    float at (int delay) const { return d[(size_t) ((w - delay) & mask)]; }
    float read (float delay) const   // 0 = the sample just pushed
    {
        const int i = (int) delay;
        const float f = delay - (float) i;
        const float y0 = at (i), y1 = at (i + 1), y2 = at (i + 2), ym = i > 0 ? at (i - 1) : y0;
        const float c1 = 0.5f * (y1 - ym), c2 = ym - 2.5f * y0 + 2.0f * y1 - 0.5f * y2, c3 = 0.5f * (y2 - ym) + 1.5f * (y0 - y1);
        return ((c3 * f + c2) * f + c1) * f + y0;
    }
};

// Four floats at once. Comparisons return masks for pick().
struct V4
{
#if LDSP_SSE
    __m128 v;
    static V4 set (float x)                              { return { _mm_set1_ps (x) }; }
    static V4 set (float a, float b, float c, float d)   { return { _mm_setr_ps (a, b, c, d) }; }
    static V4 load (const float* p)                      { return { _mm_loadu_ps (p) }; }
    void store (float* p) const                          { _mm_storeu_ps (p, v); }
    friend V4 operator+ (V4 a, V4 b)                     { return { _mm_add_ps (a.v, b.v) }; }
    friend V4 operator- (V4 a, V4 b)                     { return { _mm_sub_ps (a.v, b.v) }; }
    friend V4 operator* (V4 a, V4 b)                     { return { _mm_mul_ps (a.v, b.v) }; }
    friend V4 operator/ (V4 a, V4 b)                     { return { _mm_div_ps (a.v, b.v) }; }
    friend V4 operator< (V4 a, V4 b)                     { return { _mm_cmplt_ps (a.v, b.v) }; }
    friend V4 pick (V4 mask, V4 yes, V4 no)              { return { _mm_or_ps (_mm_and_ps (mask.v, yes.v), _mm_andnot_ps (mask.v, no.v)) }; }
    friend V4 min (V4 a, V4 b)                           { return { _mm_min_ps (a.v, b.v) }; }
    friend V4 max (V4 a, V4 b)                           { return { _mm_max_ps (a.v, b.v) }; }
    friend V4 sqrt (V4 a)                                { return { _mm_sqrt_ps (a.v) }; }
    friend V4 abs (V4 a)                                 { return { _mm_andnot_ps (_mm_set1_ps (-0.0f), a.v) }; }
    friend V4 nearest (V4 a)                             { return { _mm_cvtepi32_ps (_mm_cvtps_epi32 (a.v)) }; }
    friend V4 lowLow (V4 a, V4 b)                        { return { _mm_movelh_ps (a.v, b.v) }; }                            // a0 a1 b0 b1
    friend V4 highHigh (V4 a, V4 b)                      { return { _mm_movehl_ps (b.v, a.v) }; }                            // a2 a3 b2 b3
    friend V4 lowHigh (V4 a, V4 b)                       { return { _mm_shuffle_ps (a.v, b.v, _MM_SHUFFLE (3, 2, 1, 0)) }; } // a0 a1 b2 b3
#elif LDSP_NEON
    float32x4_t v;
    static V4 set (float x)                              { return { vdupq_n_f32 (x) }; }
    static V4 set (float a, float b, float c, float d)   { const float t[4] { a, b, c, d }; return { vld1q_f32 (t) }; }
    static V4 load (const float* p)                      { return { vld1q_f32 (p) }; }
    void store (float* p) const                          { vst1q_f32 (p, v); }
    friend V4 operator+ (V4 a, V4 b)                     { return { vaddq_f32 (a.v, b.v) }; }
    friend V4 operator- (V4 a, V4 b)                     { return { vsubq_f32 (a.v, b.v) }; }
    friend V4 operator* (V4 a, V4 b)                     { return { vmulq_f32 (a.v, b.v) }; }
    friend V4 operator/ (V4 a, V4 b)                     { return { vdivq_f32 (a.v, b.v) }; }
    friend V4 operator< (V4 a, V4 b)                     { return { vreinterpretq_f32_u32 (vcltq_f32 (a.v, b.v)) }; }
    friend V4 pick (V4 mask, V4 yes, V4 no)              { return { vbslq_f32 (vreinterpretq_u32_f32 (mask.v), yes.v, no.v) }; }
    friend V4 min (V4 a, V4 b)                           { return { vminq_f32 (a.v, b.v) }; }
    friend V4 max (V4 a, V4 b)                           { return { vmaxq_f32 (a.v, b.v) }; }
    friend V4 sqrt (V4 a)                                { return { vsqrtq_f32 (a.v) }; }
    friend V4 abs (V4 a)                                 { return { vabsq_f32 (a.v) }; }
    friend V4 nearest (V4 a)                             { return { vrndnq_f32 (a.v) }; }
    friend V4 lowLow (V4 a, V4 b)                        { return { vcombine_f32 (vget_low_f32 (a.v), vget_low_f32 (b.v)) }; }
    friend V4 highHigh (V4 a, V4 b)                      { return { vcombine_f32 (vget_high_f32 (a.v), vget_high_f32 (b.v)) }; }
    friend V4 lowHigh (V4 a, V4 b)                       { return { vcombine_f32 (vget_low_f32 (a.v), vget_high_f32 (b.v)) }; }
#else
 #error "LibreDSP needs a 64-bit Intel or ARM processor"
#endif
};

// Four filters side by side, sharing one tuning.
struct Svf4
{
    V4 s1 = V4::set (0.0f), s2 = V4::set (0.0f), lp, bp, hp;
    void tick (V4 x, float g, float k)
    {
        const V4 gv = V4::set (g);
        hp = (x - V4::set (g + k) * s1 - s2) * V4::set (1.0f / (1.0f + g * (g + k)));
        bp = gv * hp + s1;  s1 = gv * hp + bp;
        lp = gv * bp + s2;  s2 = gv * bp + lp;
    }
};

// 16-byte aligned storage for the FFT.
struct Aligned
{
    struct Free { void operator() (float* p) const { pffft_aligned_free (p); } };
    std::unique_ptr<float[], Free> p;
    size_t n = 0;
    void resize (size_t count) { p.reset ((float*) pffft_aligned_malloc (count * sizeof (float))); n = count; clear(); }
    void clear()               { if (p) std::memset (p.get(), 0, n * sizeof (float)); }
    float* get() const         { return p.get(); }
    float& operator[] (size_t i) const { return p[i]; }
};

class Fft
{
public:
    void prepare (int size, bool isComplex)
    {
        n = size;
        setup.reset (pffft_new_setup (size, isComplex ? PFFFT_COMPLEX : PFFFT_REAL));
        work.resize ((size_t) size * 2);
    }
    int size() const { return n; }
    // Interleaved, in the usual order. Real transforms put Nyquist in slot 1.
    void forward (const float* in, float* out) { pffft_transform_ordered (setup.get(), in, out, work.get(), PFFFT_FORWARD); }
    void inverse (const float* in, float* out) { pffft_transform_ordered (setup.get(), in, out, work.get(), PFFFT_BACKWARD); }
    // Faster scrambled order, only good for convolution.
    void forwardRaw (const float* in, float* out) { pffft_transform (setup.get(), in, out, work.get(), PFFFT_FORWARD); }
    void inverseRaw (const float* in, float* out) { pffft_transform (setup.get(), in, out, work.get(), PFFFT_BACKWARD); }
    void multiplyAdd (const float* a, const float* b, float* sum, float scale) { pffft_zconvolve_accumulate (setup.get(), a, b, sum, scale); }

private:
    struct Destroy { void operator() (PFFFT_Setup* s) const { pffft_destroy_setup (s); } };
    std::unique_ptr<PFFFT_Setup, Destroy> setup;
    Aligned work;
    int n = 0;
};
} // namespace ldsp
