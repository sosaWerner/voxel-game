#include "Chunk.h"
#include "Blocks.h"
#include <cstddef>

VkVertexInputBindingDescription Vertex::getBindingDescription() {
    VkVertexInputBindingDescription binding{};
    binding.binding = 0;
    binding.stride = sizeof(Vertex);
    binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    return binding;
}

std::array<VkVertexInputAttributeDescription, 4> Vertex::getAttributeDescriptions() {
    std::array<VkVertexInputAttributeDescription, 4> attrs{};

    attrs[0].binding = 0;
    attrs[0].location = 0;
    attrs[0].format = VK_FORMAT_R32G32B32_SFLOAT;
    attrs[0].offset = offsetof(Vertex, pos);

    attrs[1].binding = 0;
    attrs[1].location = 1;
    attrs[1].format = VK_FORMAT_R32G32B32_SFLOAT;
    attrs[1].offset = offsetof(Vertex, color);

    attrs[2].binding = 0;
    attrs[2].location = 2;
    attrs[2].format = VK_FORMAT_R32G32_SFLOAT;
    attrs[2].offset = offsetof(Vertex, uv);

    attrs[3].binding = 0;
    attrs[3].location = 3;
    attrs[3].format = VK_FORMAT_R32_UINT;
    attrs[3].offset = offsetof(Vertex, layer);

    return attrs;
}

Chunk generateTestChunk(const ChunkCoord& coord) {
    Chunk chunk;
    auto set = [&](int x, int y, int z, uint8_t id) { chunk.blocks[x][y][z] = id; };

    // Base terrain for every test chunk: stone, then dirt, then grass on top.
    // (Sand instead of grass for the +X neighbour, so two ground types meet.)
    const uint8_t top = (coord.x == 1) ? Block::Sand : Block::Grass;
    for (int x = 0; x < CHUNK_SIZE; x++) {
        for (int z = 0; z < CHUNK_SIZE; z++) {
            set(x, 0, z, Block::Stone);
            set(x, 1, z, Block::Dirt);
            set(x, 2, z, top);
        }
    }

    if (coord.x == 0 && coord.y == 0 && coord.z == 0) {
        // A small cottage: plank floor, timber walls, windows, a doorway, red clay roof.
        for (int x = 2; x <= 6; x++) {
            for (int z = 2; z <= 6; z++) {
                set(x, 2, z, Block::Planks);
                const bool wall = (x == 2 || x == 6 || z == 2 || z == 6);
                if (wall) {
                    set(x, 3, z, Block::TimberFrame);
                    set(x, 4, z, Block::TimberFrame);
                }
                set(x, 5, z, Block::RoofClayRed);
            }
        }
        set(4, 3, 6, Block::Air); set(4, 4, 6, Block::Air);       // doorway (south side)
        set(2, 4, 4, Block::LitWindow);                           // windows
        set(6, 4, 4, Block::LitWindow);
        set(4, 4, 2, Block::LitWindow);
        for (int x = 3; x <= 5; x++) set(x, 6, 4, Block::Thatch); // roof ridge
    }

    if (coord.x == 1 && coord.y == 0 && coord.z == 0) {
        // A display row of every block type, so each texture can be inspected.
        for (int id = 1; id < Block::Count; id++) {
            const int i = id - 1;
            set(i % CHUNK_SIZE, 3, 1 + 3 * (i / CHUNK_SIZE), static_cast<uint8_t>(id));
        }
    }
    return chunk;
}

namespace {

// Appends one quad (4 vertices + 6 indices). The corner ORDER a,b,c,d is what
// decides which side is "front" under COUNTER_CLOCKWISE + the projection Y
// flip - the face tables in generateChunkMesh are known-good, don't reorder.
inline void addFace(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices,
                    const glm::vec3& blockMin,
                    const glm::vec3& a, const glm::vec3& b,
                    const glm::vec3& c, const glm::vec3& d,
                    uint32_t layer, bool sideFace) {
    const glm::vec3 white(1.0f); // biome tint will go here later; white = untinted
    const uint32_t base = static_cast<uint32_t>(vertices.size());

    // Corners a,b sit on the face's lower edge and c,d on its upper edge for
    // every SIDE face, but image row 0 is the TOP of a texture, so side faces
    // flip V (otherwise a grass-side tile would be upside down). Top/bottom
    // faces have no "up", so they keep the plain mapping.
    const float vLow  = sideFace ? 1.0f : 0.0f;
    const float vHigh = sideFace ? 0.0f : 1.0f;

    vertices.push_back({ blockMin + a, white, {0.0f, vLow},  layer });
    vertices.push_back({ blockMin + b, white, {1.0f, vLow},  layer });
    vertices.push_back({ blockMin + c, white, {1.0f, vHigh}, layer });
    vertices.push_back({ blockMin + d, white, {0.0f, vHigh}, layer });

    const uint32_t quad[6] = { base, base + 1, base + 2, base + 2, base + 3, base };
    indices.insert(indices.end(), quad, quad + 6);
}

} // namespace

void generateChunkMesh(const Chunk& chunk,
                       std::vector<Vertex>& outVertices,
                       std::vector<uint32_t>& outIndices) {
    outVertices.clear();
    outIndices.clear();

    // Pass 1: count visible faces so each vector allocates exactly once
    // instead of growing (and copying) repeatedly while we fill it.
    size_t faceCount = 0;
    for (int x = 0; x < CHUNK_SIZE; x++)
        for (int y = 0; y < CHUNK_SIZE; y++)
            for (int z = 0; z < CHUNK_SIZE; z++) {
                if (!chunk.isSolid(x, y, z)) continue;
                faceCount += !chunk.isSolid(x + 1, y, z);
                faceCount += !chunk.isSolid(x - 1, y, z);
                faceCount += !chunk.isSolid(x, y + 1, z);
                faceCount += !chunk.isSolid(x, y - 1, z);
                faceCount += !chunk.isSolid(x, y, z + 1);
                faceCount += !chunk.isSolid(x, y, z - 1);
            }
    outVertices.reserve(faceCount * 4);
    outIndices.reserve(faceCount * 6);

    // Pass 2: emit the geometry.
    for (int x = 0; x < CHUNK_SIZE; x++) {
        for (int y = 0; y < CHUNK_SIZE; y++) {
            for (int z = 0; z < CHUNK_SIZE; z++) {
                if (!chunk.isSolid(x, y, z)) continue;
                const glm::vec3 p(x, y, z); // block's min corner in world space
                const uint8_t id = chunk.blocks[x][y][z];

                if (!chunk.isSolid(x + 1, y, z)) addFace(outVertices, outIndices, p, {1,0,1}, {1,0,0}, {1,1,0}, {1,1,1}, blockLayer(id, Face::PosX), true);  // +X
                if (!chunk.isSolid(x - 1, y, z)) addFace(outVertices, outIndices, p, {0,0,0}, {0,0,1}, {0,1,1}, {0,1,0}, blockLayer(id, Face::NegX), true);  // -X
                if (!chunk.isSolid(x, y + 1, z)) addFace(outVertices, outIndices, p, {0,1,1}, {1,1,1}, {1,1,0}, {0,1,0}, blockLayer(id, Face::PosY), false); // +Y (top)
                if (!chunk.isSolid(x, y - 1, z)) addFace(outVertices, outIndices, p, {0,0,0}, {1,0,0}, {1,0,1}, {0,0,1}, blockLayer(id, Face::NegY), false); // -Y (bottom)
                if (!chunk.isSolid(x, y, z + 1)) addFace(outVertices, outIndices, p, {0,0,1}, {1,0,1}, {1,1,1}, {0,1,1}, blockLayer(id, Face::PosZ), true);  // +Z
                if (!chunk.isSolid(x, y, z - 1)) addFace(outVertices, outIndices, p, {1,0,0}, {0,0,0}, {0,1,0}, {1,1,0}, blockLayer(id, Face::NegZ), true);  // -Z
            }
        }
    }
}
