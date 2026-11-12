#include "Chunk.h"
#include <cstddef>

VkVertexInputBindingDescription Vertex::getBindingDescription() {
    VkVertexInputBindingDescription binding{};
    binding.binding = 0;
    binding.stride = sizeof(Vertex);
    binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    return binding;
}

std::array<VkVertexInputAttributeDescription, 3> Vertex::getAttributeDescriptions() {
    std::array<VkVertexInputAttributeDescription, 3> attrs{};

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

    return attrs;
}

Chunk generateTestChunk() {
    Chunk chunk;
    for (int x = 0; x < CHUNK_SIZE; x++) {
        for (int z = 0; z < CHUNK_SIZE; z++) {
            chunk.blocks[x][0][z] = 1;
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
                    const glm::vec3& c, const glm::vec3& d) {
    const glm::vec3 white(1.0f); // the texture supplies the real colour
    const uint32_t base = static_cast<uint32_t>(vertices.size());

    vertices.push_back({ blockMin + a, white, {0.0f, 0.0f} });
    vertices.push_back({ blockMin + b, white, {1.0f, 0.0f} });
    vertices.push_back({ blockMin + c, white, {1.0f, 1.0f} });
    vertices.push_back({ blockMin + d, white, {0.0f, 1.0f} });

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

                if (!chunk.isSolid(x + 1, y, z)) addFace(outVertices, outIndices, p, {1,0,1}, {1,0,0}, {1,1,0}, {1,1,1}); // +X
                if (!chunk.isSolid(x - 1, y, z)) addFace(outVertices, outIndices, p, {0,0,0}, {0,0,1}, {0,1,1}, {0,1,0}); // -X
                if (!chunk.isSolid(x, y + 1, z)) addFace(outVertices, outIndices, p, {0,1,1}, {1,1,1}, {1,1,0}, {0,1,0}); // +Y (top)
                if (!chunk.isSolid(x, y - 1, z)) addFace(outVertices, outIndices, p, {0,0,0}, {1,0,0}, {1,0,1}, {0,0,1}); // -Y (bottom)
                if (!chunk.isSolid(x, y, z + 1)) addFace(outVertices, outIndices, p, {0,0,1}, {1,0,1}, {1,1,1}, {0,1,1}); // +Z
                if (!chunk.isSolid(x, y, z - 1)) addFace(outVertices, outIndices, p, {1,0,0}, {0,0,0}, {0,1,0}, {1,1,0}); // -Z
            }
        }
    }
}
