// Chunk.h - what a vertex looks like, what a chunk of blocks is, and the
// mesher that turns a chunk into triangles. Pure CPU-side data: nothing in
// here talks to the GPU (apart from Vertex describing its own memory layout).
#pragma once
#include "Common.h"
#include <array>
#include <cstring>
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

    bool isEmpty() const {
        const uint8_t* p = &blocks[0][0][0];
        for (int i = 0; i < CHUNK_SIZE * CHUNK_SIZE * CHUNK_SIZE; i++) if (p[i]) return false;
        return true;
    }
};

// A chunk plus a one-block border copied from its neighbours, so the mesher can
// decide face visibility and ambient occlusion across chunk edges without ever
// touching another Chunk. It is a self-contained value (about 1 KB): a worker
// thread can own a copy while the live chunks keep changing (Phase 2c).
constexpr int PAD_SIZE = CHUNK_SIZE + 2;
struct PaddedBlocks {
    uint8_t b[PAD_SIZE][PAD_SIZE][PAD_SIZE] = {}; // index = local coordinate + 1

    // Local coordinates, valid from -1 to CHUNK_SIZE inclusive.
    uint8_t at(int x, int y, int z) const { return b[x + 1][y + 1][z + 1]; }
    bool solid(int x, int y, int z) const { return at(x, y, z) != 0; }
};

// Index into the 27-entry neighbourhood array used by fillPadded: offset
// (dx,dy,dz) in chunks, each -1..1. The centre chunk is index 13.
inline int neighbourIndex(int dx, int dy, int dz) { return (dx + 1) + 3 * (dy + 1) + 9 * (dz + 1); }

// Builds the padded copy. `hood[neighbourIndex(dx,dy,dz)]` is the chunk at that
// offset from the centre, or nullptr (treated as air). Missing neighbours at
// the edge of the loaded world therefore produce real outer faces.
void fillPadded(PaddedBlocks& out, const Chunk* const hood[27]);

// Temporary test data: flat ground (stone, dirt, grass) with a cottage in
// chunk (0,0,0) and a block showcase in (1,0,0). Chunks with y != 0 are air.
Chunk generateTestChunk(const ChunkCoord& coord);

// Emits a quad for each block face that is not hidden by a solid neighbour,
// including neighbours in the padding. Each vertex colour carries baked shading:
// a per-face directional factor times a per-vertex ambient-occlusion factor,
// and quads are split along the better diagonal so AO doesn't show seams.
// Clears and refills outVertices / outIndices.
void generateChunkMesh(const PaddedBlocks& blocks,
                       std::vector<Vertex>& outVertices,
                       std::vector<uint32_t>& outIndices);

// One chunk's freshly built CPU mesh, waiting to be uploaded. An empty mesh
// means "this chunk now has nothing to draw".
struct MeshUpdate {
    ChunkCoord coord;
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
};

// Convenience for a lone chunk (all neighbours treated as air).
void generateChunkMesh(const Chunk& chunk,
                       std::vector<Vertex>& outVertices,
                       std::vector<uint32_t>& outIndices);
