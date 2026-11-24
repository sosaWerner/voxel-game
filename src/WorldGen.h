// WorldGen.h - procedural terrain: landforms (plains, foothills, mountain
// ranges, craters) and a simple ground-cover pass (grass, sand, rock).
//
// This is ground only. Trees, foliage, flowers, herbs, mushrooms and water come
// in later passes that read heightAt()/surface info from here.
//
// Everything is a pure function of (seed, x, z), so chunks can be generated in
// any order on any thread and always agree at their borders.
#pragma once
#include "Chunk.h"
#include <cstdint>

struct TerrainParams {
    int seaLevel = 16;        // reserved for the water pass; also decides shore sand
    int maxHeight = 61;       // terrain never exceeds this (world is 64 blocks tall for now)

    // Landform scales, in blocks per noise period (bigger = broader features).
    float continentScale = 260.0f;   // broad lowlands vs highlands
    float rangeScale     = 300.0f;   // where mountain ranges sit
    float ridgeScale     = 70.0f;    // crests inside a range
    float hillScale      = 45.0f;    // rolling hills

    float mountainHeight = 34.0f;    // crest height above the foothills
    float foothillLift   = 9.0f;     // gentle rise leading into mountains

    // Craters live on a grid of cells; each cell may hold one.
    int   craterCell     = 160;
    float craterChance   = 0.22f;
    float craterMinRadius = 10.0f, craterMaxRadius = 26.0f;
};

// What a column looks like at one (x, z): final height and landform info.
struct TerrainSample {
    float height = 0;        // surface height in blocks (continuous)
    float mountain = 0;      // 0..1, how much this spot is a mountain range
    float foothill = 0;      // 0..1, how much it is foothill / uplands
    float craterD = 99;      // normalised distance to the nearest crater centre (<1 = inside the bowl)
    float temperature = 0;   // -1..1
    float humidity = 0;      // -1..1
};

class TerrainGenerator {
public:
    explicit TerrainGenerator(uint64_t seed = 1337, TerrainParams params = {}) : seed_(seed), p_(params) {}

    TerrainSample sample(int wx, int wz) const;
    int heightAt(int wx, int wz) const { return static_cast<int>(std::floor(sample(wx, wz).height)); }

    // Top block of the ground at (x, z): same rules generate() uses.
    uint8_t surfaceBlock(int wx, int wz) const;

    // Fills one chunk (thread-safe, deterministic).
    Chunk generate(const ChunkCoord& coord) const;

    uint64_t seed() const { return seed_; }
    const TerrainParams& params() const { return p_; }

private:
    float baseHeight(float x, float z, float& mountain, float& foothill) const;
    uint64_t seed_;
    TerrainParams p_;
};
