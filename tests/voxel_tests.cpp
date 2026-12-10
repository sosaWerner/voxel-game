// Headless tests: mesher correctness and the ChunkManager threading model.
// No window or GPU needed. Build with -DVOXEL_SANITIZE=address or =thread to
// check memory safety / data races.
#include "Blocks.h"
#include "Chunk.h"
#include "ChunkManager.h"
#include "Player.h"
#include "WorldGen.h"

#include <atomic>
#include <chrono>
#include <stdexcept>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <random>
#include <thread>

static int g_failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); g_failures++; } } while (0)

static uint64_t hashMesh(const std::vector<Vertex>& v, const std::vector<uint32_t>& i) {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](const void* p, size_t n) {
        const unsigned char* b = static_cast<const unsigned char*>(p);
        for (size_t k = 0; k < n; k++) { h ^= b[k]; h *= 1099511628211ull; }
    };
    mix(v.data(), v.size() * sizeof(Vertex));
    mix(i.data(), i.size() * sizeof(uint32_t));
    return h;
}

static Chunk fullChunk(uint8_t id) {
    Chunk c;
    std::memset(c.blocks, id, sizeof(c.blocks));
    return c;
}

static void testMesher() {
    std::printf("mesher\n");
    std::vector<Vertex> v; std::vector<uint32_t> i;

    // A lone block: 6 faces.
    Chunk one; one.blocks[3][3][3] = Block::Stone;
    generateChunkMesh(one, v, i);
    CHECK(v.size() == 24 && i.size() == 36);

    // A full chunk alone: only the 6 outer sides, 64 faces each.
    Chunk full = fullChunk(Block::Stone);
    generateChunkMesh(full, v, i);
    CHECK(v.size() == 6 * 64 * 4);

    // Two full chunks side by side: the shared wall must disappear.
    const Chunk* hood[27] = {};
    hood[neighbourIndex(0, 0, 0)] = &full;
    hood[neighbourIndex(1, 0, 0)] = &full;
    PaddedBlocks pad; fillPadded(pad, hood);
    generateChunkMesh(pad, v, i);
    CHECK(v.size() == 5 * 64 * 4); // +X wall hidden by the neighbour

    // Open flat ground: the top face of an unobstructed block is fully lit.
    Chunk flat;
    for (int x = 0; x < CHUNK_SIZE; x++) for (int z = 0; z < CHUNK_SIZE; z++) flat.blocks[x][0][z] = Block::Grass;
    generateChunkMesh(flat, v, i);
    bool allLit = true;
    for (size_t k = 0; k < v.size(); k += 4) if (v[k].pos.y == 1.0f && v[k + 1].pos.y == 1.0f && v[k + 2].pos.y == 1.0f
        && v[k + 3].pos.y == 1.0f && v[k].color.x != 1.0f) allLit = false;
    CHECK(allLit);

    // A step: the block next to a taller block must be darker at the touching corner.
    Chunk step = flat;
    step.blocks[4][1][4] = Block::Stone;
    generateChunkMesh(step, v, i);
    float minLit = 1.0f;
    for (const Vertex& vert : v) if (vert.pos.y == 1.0f && vert.pos.x >= 4.0f && vert.pos.x <= 5.0f &&
                                      vert.pos.z >= 4.0f && vert.pos.z <= 5.0f) minLit = std::min(minLit, vert.color.x);
    CHECK(minLit < 1.0f);

    // Every index must be in range, and the count a multiple of 6 per quad.
    CHECK(i.size() % 6 == 0);
    for (uint32_t idx : i) CHECK(idx < v.size());

    // Chunk border AO: a block on the +X edge of chunk A with a neighbour block
    // diagonally in chunk B must produce the same mesh as the merged world.
    Chunk a, b;
    for (int x = 0; x < CHUNK_SIZE; x++) for (int z = 0; z < CHUNK_SIZE; z++) { a.blocks[x][0][z] = Block::Dirt; b.blocks[x][0][z] = Block::Dirt; }
    b.blocks[0][1][4] = Block::Stone;
    const Chunk* h2[27] = {}; h2[13] = &a; h2[neighbourIndex(1, 0, 0)] = &b;
    PaddedBlocks p2; fillPadded(p2, h2);
    std::vector<Vertex> v1; std::vector<uint32_t> i1;
    generateChunkMesh(p2, v1, i1);
    float edgeMin = 1.0f;
    for (const Vertex& vert : v1) if (vert.pos.y == 1.0f && vert.pos.x == 8.0f) edgeMin = std::min(edgeMin, vert.color.x);
    CHECK(edgeMin < 1.0f); // AO sees across the chunk border
}

static ChunkGenerator slowGenerator(int maxMicros, unsigned seed) {
    return [maxMicros, seed](const ChunkCoord& c) {
        // Deterministic per-coordinate delay so jobs finish out of order.
        std::mt19937 rng(seed ^ static_cast<unsigned>(c.x * 73856093) ^ static_cast<unsigned>(c.z * 19349663));
        if (maxMicros) std::this_thread::sleep_for(std::chrono::microseconds(rng() % maxMicros));
        return generateTestChunk(c);
    };
}

struct Tracker {
    std::map<ChunkCoord, MeshUpdate> gpu; // what the "renderer" currently holds
    void apply(ChunkManager::Output& out) {
        for (auto& c : out.removed) gpu.erase(c);
        for (auto& u : out.uploads) {
            if (u.vertices.empty()) gpu.erase(u.coord);
            else gpu[u.coord] = std::move(u);
        }
        out.removed.clear(); out.uploads.clear();
    }
};

static bool settle(ChunkManager& m, Tracker& t, const glm::vec3& pos, int maxFrames = 20000) {
    ChunkManager::Output out;
    for (int f = 0; f < maxFrames; f++) {
        m.update(pos, out);
        t.apply(out);
        if (m.idle()) return true;
        std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
    return false;
}

// Every chunk's uploaded mesh must equal a single-threaded reference built from
// the final world data. Proves tickets + neighbour invalidation leave no stale mesh.
static void verifyAgainstReference(ChunkManager& m, Tracker& t, const glm::vec3& pos, int radius, int yMax = 1) {
    const int cx = static_cast<int>(pos.x) / CHUNK_SIZE, cz = static_cast<int>(pos.z) / CHUNK_SIZE;
    size_t checked = 0;
    for (int dz = -radius - 2; dz <= radius + 2; dz++)
        for (int dx = -radius - 2; dx <= radius + 2; dx++)
            for (int y = 0; y <= yMax; y++) {
                const ChunkCoord c{ cx + dx, y, cz + dz };
                const Chunk* self = m.chunkAt(c);
                if (!self) { CHECK(t.gpu.find(c) == t.gpu.end()); continue; }
                const Chunk* hood[27] = {};
                bool interior = true; // all horizontal neighbours loaded
                for (int a = -1; a <= 1; a++) for (int b = -1; b <= 1; b++) for (int d = -1; d <= 1; d++) {
                    hood[neighbourIndex(d, b, a)] = m.chunkAt({ c.x + d, c.y + b, c.z + a });
                    if (b == 0 && !hood[neighbourIndex(d, b, a)]) interior = false;
                }
                // By design, chunks on the trailing edge are NOT remeshed when a
                // neighbour unloads (hysteresis, avoids thrash). Only interior
                // chunks are required to match the reference exactly.
                if (!interior) continue;
                PaddedBlocks pad; fillPadded(pad, hood);
                std::vector<Vertex> v; std::vector<uint32_t> i;
                generateChunkMesh(pad, v, i);
                auto it = t.gpu.find(c);
                if (v.empty()) { CHECK(it == t.gpu.end()); continue; }
                CHECK(it != t.gpu.end());
                if (it != t.gpu.end()) CHECK(hashMesh(it->second.vertices, it->second.indices) == hashMesh(v, i));
                checked++;
            }
    std::printf("  verified %zu meshes against single-thread reference\n", checked);
}

static void testStreaming() {
    std::printf("chunk manager: streaming, out-of-order jobs, movement\n");
    ChunkManagerConfig cfg; cfg.radius = 5; cfg.threads = 4; cfg.maxUploadsPerFrame = 6;
    ChunkManager m(slowGenerator(400, 7), cfg);
    Tracker t;
    glm::vec3 pos(4, 6, 4);
    CHECK(settle(m, t, pos));
    verifyAgainstReference(m, t, pos, cfg.radius);
    CHECK(m.stats().loaded > 100);

    // Walk across many chunk borders, updating every "frame" without waiting.
    ChunkManager::Output out;
    for (int step = 0; step < 400; step++) {
        pos.x += 1.7f; pos.z -= 0.9f;
        m.update(pos, out); t.apply(out);
        std::this_thread::sleep_for(std::chrono::microseconds(150));
    }
    CHECK(settle(m, t, pos));
    verifyAgainstReference(m, t, pos, cfg.radius);

    // Teleport far away WHILE jobs are in flight: their answers must be dropped.
    for (int hop = 1; hop <= 6; hop++) {
        pos = glm::vec3(5000.0f * hop, 6, -5000.0f * hop);
        for (int step = 0; step < 3; step++) { m.update(pos, out); t.apply(out); }
        std::this_thread::sleep_for(std::chrono::microseconds(100));
    }
    CHECK(settle(m, t, pos));
    verifyAgainstReference(m, t, pos, cfg.radius);
    const ChunkManagerStats s = m.stats();
    std::printf("  generated=%llu meshes=%llu staleDropped=%llu failed=%llu\n",
                (unsigned long long)s.generated, (unsigned long long)s.meshesBuilt,
                (unsigned long long)s.staleDropped, (unsigned long long)s.failed);
    CHECK(s.failed == 0);
    CHECK(s.staleDropped > 0); // the teleport must have produced dropped results
    // Old region fully unloaded from the "GPU".
    CHECK(t.gpu.size() < 2000);
}

static void testTerrainStreaming() {
    std::printf("chunk manager: streaming real terrain (64-block-tall world)\n");
    const TerrainGenerator terrain(2024);
    ChunkManagerConfig cfg; cfg.radius = 5; cfg.yMin = 0; cfg.yMax = 7; cfg.threads = 4; cfg.maxUploadsPerFrame = 12;
    ChunkManager m([&terrain](const ChunkCoord& c) { return terrain.generate(c); }, cfg);
    Tracker t;
    glm::vec3 pos(0.5f, 40.0f, 0.5f);
    CHECK(settle(m, t, pos));
    verifyAgainstReference(m, t, pos, cfg.radius, 7);
    ChunkManager::Output out;
    for (int step = 0; step < 300; step++) {
        pos.x += 2.3f; pos.z += 1.1f;
        m.update(pos, out); t.apply(out);
        std::this_thread::sleep_for(std::chrono::microseconds(150));
    }
    CHECK(settle(m, t, pos));
    verifyAgainstReference(m, t, pos, cfg.radius, 7);
    CHECK(m.stats().failed == 0);
}

static void testShutdown() {
    std::printf("chunk manager: destroy with jobs in flight (x60)\n");
    for (int n = 0; n < 60; n++) {
        ChunkManagerConfig cfg; cfg.radius = 4; cfg.threads = 3;
        ChunkManager m(slowGenerator(1500, 100 + n), cfg);
        ChunkManager::Output out;
        m.update(glm::vec3(0), out);
        if (n % 2) { std::this_thread::sleep_for(std::chrono::microseconds(300 * (n % 7))); m.update(glm::vec3(40, 0, 0), out); }
    } // destructor joins workers; ASan/TSan watch for use-after-free and races
    CHECK(true);
}

static void testFailingGenerator() {
    std::printf("chunk manager: generator that throws\n");
    std::atomic<int> calls{0};
    ChunkGenerator bad = [&calls](const ChunkCoord& c) -> Chunk {
        if (calls++ % 5 == 0) throw std::runtime_error("boom");
        return generateTestChunk(c);
    };
    ChunkManagerConfig cfg; cfg.radius = 3; cfg.threads = 2;
    ChunkManager m(bad, cfg);
    Tracker t;
    CHECK(settle(m, t, glm::vec3(0)));
    CHECK(m.stats().failed > 0);
    CHECK(m.stats().loaded > 0);
}

static void testWorldGen() {
    std::printf("world generation\n");
    const TerrainGenerator a(42), a2(42), b(43);

    // Deterministic per seed, different between seeds.
    int diff = 0, same = 0;
    for (int i = 0; i < 400; i++) {
        const int x = i * 37 - 5000, z = i * -53 + 1200;
        same += a.heightAt(x, z) == a2.heightAt(x, z);
        diff += a.heightAt(x, z) != b.heightAt(x, z);
    }
    CHECK(same == 400);
    CHECK(diff > 200);

    // generate() agrees with heightAt()/surfaceBlock() for every column, across
    // chunk borders and negative coordinates.
    int mismatches = 0;
    for (int cz = -3; cz <= 2; cz++) for (int cx = -3; cx <= 2; cx++) {
        std::vector<Chunk> column;
        for (int cy = 0; cy < 8; cy++) column.push_back(a.generate({ cx, cy, cz }));
        for (int z = 0; z < CHUNK_SIZE; z++) for (int x = 0; x < CHUNK_SIZE; x++) {
            const int wx = cx * CHUNK_SIZE + x, wz = cz * CHUNK_SIZE + z;
            const int h = a.heightAt(wx, wz);
            int top = -1;
            for (int y = 63; y >= 0; y--) if (column[y / CHUNK_SIZE].blocks[x][y % CHUNK_SIZE][z]) { top = y; break; }
            if (top != h) mismatches++;
            else if (column[top / CHUNK_SIZE].blocks[x][top % CHUNK_SIZE][z] != a.surfaceBlock(wx, wz)) mismatches++;
            // solid all the way down (no floating blocks or holes)
            for (int y = 0; y <= top; y++) if (!column[y / CHUNK_SIZE].blocks[x][y % CHUNK_SIZE][z]) mismatches++;
        }
    }
    CHECK(mismatches == 0);

    // Landforms actually occur, and heights stay inside the world.
    int minH = 999, maxH = -999, mountains = 0, foothills = 0, craters = 0, plains = 0;
    float rimMax = -1, bowlMin = 999;
    for (int z = -3000; z < 3000; z += 6) for (int x = -3000; x < 3000; x += 6) {
        const TerrainSample s = a.sample(x, z);
        minH = std::min(minH, (int)s.height); maxH = std::max(maxH, (int)s.height);
        mountains += s.mountain > 0.5f;
        foothills += s.foothill > 0.5f && s.mountain < 0.2f;
        plains += s.foothill < 0.1f;
        if (s.craterD < 0.5f) { craters++; bowlMin = std::min(bowlMin, s.height); }
    }
    std::printf("  heights %d..%d  mountain=%d foothill=%d plain=%d crater-samples=%d\n", minH, maxH, mountains, foothills, plains, craters);
    CHECK(minH >= 2 && maxH <= a.params().maxHeight);
    CHECK(mountains > 500);
    CHECK(foothills > 500);
    CHECK(plains > 5000);
    CHECK(craters > 50);
    (void)rimMax; (void)bowlMin;

    // A crater is a bowl with a raised rim: find one and compare centre vs rim ring.
    bool foundBowl = false;
    for (int z = -2000; z < 2000 && !foundBowl; z += 4) for (int x = -2000; x < 2000 && !foundBowl; x += 4) {
        const TerrainSample c = a.sample(x, z);
        if (c.craterD > 0.08f || c.craterD < 0.0f) continue;
        // walk outward to the rim (d ~ 1) along +x and compare
        float rim = c.height;
        for (int k = 4; k < 60; k += 2) rim = std::max(rim, a.sample(x + k, z).height);
        if (rim - c.height >= 4.0f) foundBowl = true;
    }
    CHECK(foundBowl);

    // Generation cost (informational): one full column of 8 chunks.
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 200; i++) a.generate({ i, i % 8, -i });
    const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / 200.0;
    std::printf("  generate(): %.0f us per chunk\n", us);
}

static void testPlayer() {
    std::printf("player\n");
    // Flat ground (top at y=10), a 1-block step at x>=5, a tall wall at z>=5.
    const SolidQuery world = [](int x, int y, int z) {
        return y < 10 || (x >= 5 && y < 11) || (z >= 5 && y < 20);
    };
    const float dt = 1.0f / 60.0f;
    const glm::vec3 none(0.0f);
    auto run = [&](Player& p, int frames, glm::vec3 walk, bool jump) {
        for (int i = 0; i < frames; i++) p.update(dt, walk, jump, world);
    };

    Player p;
    p.placeAtEye({ 0.5f, 20.0f, 0.5f }, world);
    run(p, 180, none, false);
    CHECK(p.onGround && std::abs(p.feet.y - 10.0f) < 0.01f);   // falls and lands

    run(p, 180, { 4.5f, 0, 0 }, false);
    CHECK(p.feet.x < 4.71f && p.feet.x > 4.65f);                // stopped by the step
    run(p, 60, { 4.5f, 0, 0 }, true);
    run(p, 60, none, false);
    CHECK(p.feet.x > 5.0f && std::abs(p.feet.y - 11.0f) < 0.01f); // jumped onto it

    run(p, 180, { 0, 0, 4.5f }, true);
    CHECK(p.feet.z < 4.71f);                                    // wall too tall to jump

    Player buried;
    buried.placeAtEye({ 0.5f, 5.0f, 0.5f }, world);
    CHECK(buried.feet.y >= 10.0f);                              // lifted out of ground

    Player stalled;
    stalled.placeAtEye({ 0.5f, 40.0f, 0.5f }, world);
    stalled.update(30.0f, none, false, world);
    CHECK(stalled.feet.y > 38.0f);                              // a stall is clamped
}

int main() {
    testPlayer();
    testWorldGen();
    testMesher();
    testStreaming();
    testTerrainStreaming();
    testShutdown();
    testFailingGenerator();
    if (g_failures) { std::printf("%d CHECK(S) FAILED\n", g_failures); return 1; }
    std::printf("ALL TESTS PASSED\n");
    return 0;
}
