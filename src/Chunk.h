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

    // Tells the pipeline how to read one Vertex out of the vertex buffer.
    static VkVertexInputBindingDescription getBindingDescription();
    static std::array<VkVertexInputAttributeDescription, 3> getAttributeDescriptions();
};

// A chunk is a fixed-size 3D grid of block IDs. 0 = air, anything else =
// solid for now (real block TYPES come later).
constexpr int CHUNK_SIZE = 8;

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
Chunk generateTestChunk();

// Emits a quad for each block face whose neighbour is NOT solid (face
// culling). Clears and refills outVertices / outIndices.
void generateChunkMesh(const Chunk& chunk,
                       std::vector<Vertex>& outVertices,
                       std::vector<uint32_t>& outIndices);
