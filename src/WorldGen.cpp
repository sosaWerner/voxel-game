#include "WorldGen.h"
#include "Blocks.h"
#include "Noise.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

using namespace noise;

// Terrain height before craters. Also reports how "mountainous" the spot is.
float TerrainGenerator::baseHeight(float x, float z, float& mountain, float& foothill) const {
    // Domain warp: bends everything so features aren't axis-aligned.
    const float wx = x + 38.0f * fbm(seed_ + 11, x / 120.0f, z / 120.0f, 2);
    const float wz = z + 38.0f * fbm(seed_ + 12, x / 120.0f, z / 120.0f, 2);

    // Broad lowland/highland shape.
    const float continent = 1.6f * fbm(seed_ + 1, wx / p_.continentScale, wz / p_.continentScale, 3);
    float h = 22.0f + continent * 9.0f;

    // Rolling hills; flatter in lowlands, livelier uplands.
    const float hills = fbm(seed_ + 2, wx / p_.hillScale, wz / p_.hillScale, 4);

    // Where do mountain ranges sit? Two thresholds on one slow noise give a
    // wide foothill zone around a narrower mountain core.
    // Perlin fbm rarely leaves about +-0.5, so scale it up to use the full threshold range.
    const float range = 2.0f * fbm(seed_ + 3, wx / p_.rangeScale, wz / p_.rangeScale, 2);
    foothill = smoothstep(0.10f, 0.50f, range);
    mountain = smoothstep(0.35f, 0.80f, range);

    h += hills * (3.0f + 5.0f * foothill);
    h += foothill * foothill * p_.foothillLift;

    // Mountain crests: ridged noise, only inside the mountain zone.
    const float ridge = ridged(seed_ + 4, wx / p_.ridgeScale, wz / p_.ridgeScale, 4);
    h += mountain * mountain * (0.25f + 0.75f * ridge) * p_.mountainHeight;
    return h;
}

TerrainSample TerrainGenerator::sample(int wx, int wz) const {
    TerrainSample s;
    const float x = static_cast<float>(wx) + 0.5f, z = static_cast<float>(wz) + 0.5f;
    float h = baseHeight(x, z, s.mountain, s.foothill);

    // Craters: each grid cell may contain one. A crater's influence reaches
    // 1.7 radii (<= 44 blocks) which is less than a cell, so checking the
    // 3x3 cells around the point is enough.
    const int cell = p_.craterCell;
    const int cx0 = static_cast<int>(std::floor(static_cast<float>(wx) / cell));
    const int cz0 = static_cast<int>(std::floor(static_cast<float>(wz) / cell));
    for (int dz = -1; dz <= 1; dz++) {
        for (int dx = -1; dx <= 1; dx++) {
            const int cx = cx0 + dx, cz = cz0 + dz;
            const uint64_t hsh = hash2(seed_ + 99, cx, cz);
            if (unit(hsh) > p_.craterChance) continue;
            const float centreX = (cx + 0.2f + 0.6f * unit(hash64(hsh + 1))) * cell;
            const float centreZ = (cz + 0.2f + 0.6f * unit(hash64(hsh + 2))) * cell;
            const float radius = lerp(p_.craterMinRadius, p_.craterMaxRadius, unit(hash64(hsh + 3)));
            const float ddx = x - centreX, ddz = z - centreZ;
            const float d = std::sqrt(ddx * ddx + ddz * ddz) / radius;
            if (d >= 1.7f) continue;

            float cm, cf;
            const float centreH = baseHeight(centreX, centreZ, cm, cf);
            if (cm > 0.5f) continue; // no craters inside the high mountain core

            // Flatten the ground toward the crater's own level, then carve the
            // bowl and raise the rim (an exponential bump near d = 1).
            const float flatten = 1.0f - smoothstep(0.9f, 1.7f, d);
            h = lerp(h, centreH, flatten);
            const float depth = 0.45f * radius;
            const float rim = 0.16f * radius;
            if (d < 1.0f) h -= depth * (1.0f - d * d);
            h += rim * std::exp(-((d - 1.0f) / 0.22f) * ((d - 1.0f) / 0.22f));
            s.craterD = std::min(s.craterD, d);
        }
    }

    s.height = std::min(std::max(h, 2.0f), static_cast<float>(p_.maxHeight));
    s.temperature = 2.0f * fbm(seed_ + 5, x / 400.0f, z / 400.0f, 2);
    s.humidity    = 2.0f * fbm(seed_ + 6, x / 400.0f, z / 400.0f, 2);
    return s;
}

namespace {
struct Column { int height; uint8_t top; uint8_t under; int depth; };

// Ground cover for one column. `slope` is the largest height difference to a
// horizontal neighbour; steep faces show bare rock.
Column coverFor(const TerrainParams& p, const TerrainSample& s, int slope) {
    Column c{ static_cast<int>(std::floor(s.height)), Block::Grass, Block::Dirt, 3 };
    if (s.craterD < 0.85f)                     { c.top = Block::Stone; c.under = Block::Stone; }       // scorched bowl
    else if (c.height >= 46 || slope >= 3)     { c.top = Block::Stone; c.under = Block::Stone; }       // peaks and cliffs
    else if (s.temperature > 0.40f && s.humidity < 0.0f) { c.top = Block::Sand; c.under = Block::Sand; c.depth = 4; } // desert
    else if (c.height <= p.seaLevel + 2)       { c.top = Block::Sand; c.under = Block::Sand; c.depth = 3; } // shore
    return c;
}
} // namespace

uint8_t TerrainGenerator::surfaceBlock(int wx, int wz) const {
    const TerrainSample s = sample(wx, wz);
    const int h = static_cast<int>(std::floor(s.height));
    auto hAt = [&](int x, int z) { return heightAt(x, z); };
    const int slope = std::max({ std::abs(h - hAt(wx + 1, wz)), std::abs(h - hAt(wx - 1, wz)),
                                 std::abs(h - hAt(wx, wz + 1)), std::abs(h - hAt(wx, wz - 1)) });
    return coverFor(p_, s, slope).top;
}

Chunk TerrainGenerator::generate(const ChunkCoord& coord) const {
    Chunk chunk;
    const int ox = coord.x * CHUNK_SIZE, oy = coord.y * CHUNK_SIZE, oz = coord.z * CHUNK_SIZE;

    // Sample heights on a 1-block border so slope can be measured at the edges.
    TerrainSample samples[CHUNK_SIZE + 2][CHUNK_SIZE + 2];
    int heights[CHUNK_SIZE + 2][CHUNK_SIZE + 2];
    for (int z = 0; z < CHUNK_SIZE + 2; z++)
        for (int x = 0; x < CHUNK_SIZE + 2; x++) {
            samples[x][z] = sample(ox + x - 1, oz + z - 1);
            heights[x][z] = static_cast<int>(std::floor(samples[x][z].height));
        }

    for (int z = 0; z < CHUNK_SIZE; z++) {
        for (int x = 0; x < CHUNK_SIZE; x++) {
            const int hx = x + 1, hz = z + 1;
            const int h = heights[hx][hz];
            const int slope = std::max({ std::abs(h - heights[hx + 1][hz]), std::abs(h - heights[hx - 1][hz]),
                                         std::abs(h - heights[hx][hz + 1]), std::abs(h - heights[hx][hz - 1]) });
            const Column col = coverFor(p_, samples[hx][hz], slope);
            for (int y = 0; y < CHUNK_SIZE; y++) {
                const int wy = oy + y;
                uint8_t id = Block::Air;
                if (wy == col.height)                         id = col.top;
                else if (wy < col.height && wy >= col.height - col.depth) id = col.under;
                else if (wy < col.height)                     id = Block::Stone;
                chunk.blocks[x][y][z] = id;
            }
        }
    }
    return chunk;
}
