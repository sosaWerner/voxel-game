// Chunk.h - what a vertex looks like, what a chunk of blocks is, and the
// mesher that turns a chunk into triangles. Pure CPU-side data: nothing in
// here talks to the GPU (apart from Vertex describing its own memory layout).
#pragma once
#include "Common.h"
#include <array>
#include <vector>

struct Vertex {
    glm::vec3 pos;
    glm::vec3 color;
    glm::vec2 uv;
    uint32_t layer; // block texture array layer (see Blocks.h)

    // Tells the pipeline how to read one Vertex out of the vertex buffer.
    static VkVertexInputBindingDescription getBindingDescription();
    static std::array<VkVertexInputAttributeDescription, 4> getAttributeDescriptions();
};
static_assert(sizeof(Vertex) == 36, "Vertex layout changed: update getAttributeDescriptions and the shader");

// A chunk is a fixed-size 3D grid of block IDs (see Blocks.h). 0 = air,
// anything else is solid and picks its textures from the block registry.
constexpr int CHUNK_SIZE = 8;

// Integer position of a chunk in the world grid (in chunks, not blocks).
struct ChunkCoord {
    int x = 0, y = 0, z = 0;
    bool operator==(const ChunkCoord& o) const { return x == o.x && y == o.y && z == o.z; }
    bool operator<(const ChunkCoord& o) const { // ordering for std::map
        if (x != o.x) return x < o.x;
        if (y != o.y) return y < o.y;
        return z < o.z;
    }
};

// World-space position of a chunk's min corner. Meshes are built in
// chunk-LOCAL space (0..CHUNK_SIZE); this origin is added on the GPU.
inline glm::vec3 chunkOrigin(const ChunkCoord& c) {
    return glm::vec3(c.x, c.y, c.z) * static_cast<float>(CHUNK_SIZE);
}

struct Chunk {
    uint8_t blocks[CHUNK_SIZE][CHUNK_SIZE][CHUNK_SIZE] = {}; // zero-initialized = all air

    bool isSolid(int x, int y, int z) const {
        if (x < 0 || x >= CHUNK_SIZE || y < 0 || y >= CHUNK_SIZE || z < 0 || z >= CHUNK_SIZE) {
            return false; // anything outside the chunk counts as empty
        }
        return blocks[x][y][z] != 0;
    }
};

// Temporary test data: a flat 8x8 platform, one block thick.
Chunk generateTestChunk(const ChunkCoord& coord);

// Emits a quad for each block face whose neighbour is NOT solid (face
// culling). Clears and refills outVertices / outIndices.
void generateChunkMesh(const Chunk& chunk,
                       std::vector<Vertex>& outVertices,
                       std::vector<uint32_t>& outIndices);
