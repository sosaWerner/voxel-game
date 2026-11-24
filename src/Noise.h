// Noise.h - deterministic, platform-independent 2D noise for world generation.
//
// No std::shuffle, no rand(), no std::sin/cos in the hot path: the permutation
// comes from an integer hash and the gradients from a fixed constant table, so
// the same seed gives the same world on every compiler and OS (the LumberJack
// demo's std::shuffle did not guarantee that). All functions are const and
// thread-safe, so chunk-generation workers can share one instance.
#pragma once
#include <cmath>
#include <cstdint>

namespace noise {

// splitmix64 finaliser: a good 64-bit integer hash.
inline uint64_t hash64(uint64_t x) {
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}

inline uint64_t hash2(uint64_t seed, int64_t x, int64_t y) {
    return hash64(seed ^ hash64(static_cast<uint64_t>(x) * 0x632BE59BD9B4E019ull + hash64(static_cast<uint64_t>(y))));
}

// Uniform float in [0,1) from a hash.
inline float unit(uint64_t h) { return static_cast<float>(h >> 40) * (1.0f / 16777216.0f); }

inline float smoothstep(float a, float b, float x) {
    float t = (x - a) / (b - a);
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return t * t * (3.0f - 2.0f * t);
}
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }

// Classic 2D gradient (Perlin) noise, range about [-1, 1].
inline float perlin(uint64_t seed, float x, float y) {
    static const float gx[16] = { 1, 0.92388f, 0.70711f, 0.38268f, 0, -0.38268f, -0.70711f, -0.92388f,
                                  -1, -0.92388f, -0.70711f, -0.38268f, 0, 0.38268f, 0.70711f, 0.92388f };
    static const float gy[16] = { 0, 0.38268f, 0.70711f, 0.92388f, 1, 0.92388f, 0.70711f, 0.38268f,
                                  0, -0.38268f, -0.70711f, -0.92388f, -1, -0.92388f, -0.70711f, -0.38268f };
    const float fx = std::floor(x), fy = std::floor(y);
    const int64_t ix = static_cast<int64_t>(fx), iy = static_cast<int64_t>(fy);
    const float tx = x - fx, ty = y - fy;
    auto grad = [&](int64_t cx, int64_t cy, float dx, float dy) {
        const uint64_t g = hash2(seed, cx, cy) & 15u;
        return gx[g] * dx + gy[g] * dy;
    };
    auto fade = [](float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); };
    const float u = fade(tx), v = fade(ty);
    const float n00 = grad(ix, iy, tx, ty),         n10 = grad(ix + 1, iy, tx - 1, ty);
    const float n01 = grad(ix, iy + 1, tx, ty - 1), n11 = grad(ix + 1, iy + 1, tx - 1, ty - 1);
    return lerp(lerp(n00, n10, u), lerp(n01, n11, u), v) * 1.4142f; // scaled toward [-1,1]
}

// Fractal sum of octaves, normalised to about [-1, 1].
inline float fbm(uint64_t seed, float x, float y, int octaves, float lacunarity = 2.0f, float gain = 0.5f) {
    float sum = 0.0f, amp = 1.0f, norm = 0.0f, freq = 1.0f;
    for (int i = 0; i < octaves; i++) {
        sum += amp * perlin(seed + static_cast<uint64_t>(i) * 0x9E37ull, x * freq, y * freq);
        norm += amp; amp *= gain; freq *= lacunarity;
    }
    return sum / norm;
}

// Ridged noise in [0,1]: sharp crests, good for mountain ranges.
inline float ridged(uint64_t seed, float x, float y, int octaves) {
    float sum = 0.0f, amp = 1.0f, norm = 0.0f, freq = 1.0f, weight = 1.0f;
    for (int i = 0; i < octaves; i++) {
        float n = 1.0f - std::fabs(perlin(seed + static_cast<uint64_t>(i) * 0x7F4Bull, x * freq, y * freq));
        n *= n;
        n *= weight;
        weight = n * 2.0f; weight = weight > 1.0f ? 1.0f : weight;
        sum += n * amp; norm += amp; amp *= 0.5f; freq *= 2.0f;
    }
    return sum / norm;
}

} // namespace noise
