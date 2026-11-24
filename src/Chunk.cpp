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
    if (coord.y != 0) return chunk; // only the y = 0 layer has ground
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

void fillPadded(PaddedBlocks& out, const Chunk* const hood[27]) {
    for (int pz = 0; pz < PAD_SIZE; pz++) {
        for (int py = 0; py < PAD_SIZE; py++) {
            for (int px = 0; px < PAD_SIZE; px++) {
                const int x = px - 1, y = py - 1, z = pz - 1; // local coords, -1..CHUNK_SIZE
                const int dx = (x < 0) ? -1 : (x >= CHUNK_SIZE ? 1 : 0);
                const int dy = (y < 0) ? -1 : (y >= CHUNK_SIZE ? 1 : 0);
                const int dz = (z < 0) ? -1 : (z >= CHUNK_SIZE ? 1 : 0);
                const Chunk* c = hood[neighbourIndex(dx, dy, dz)];
                uint8_t v = 0;
                if (c) v = c->blocks[x - dx * CHUNK_SIZE][y - dy * CHUNK_SIZE][z - dz * CHUNK_SIZE];
                out.b[px][py][pz] = v;
            }
        }
    }
}

namespace {

// Baked lighting (no light system yet): a fixed "sun from above" factor per
// face direction, times ambient occlusion per vertex.
constexpr bool  kBakedShading = true;
constexpr float kAoBrightness[4] = { 0.50f, 0.70f, 0.85f, 1.00f }; // index = 3 - occluders

// One block face: outward normal, its 4 corners (the order is what decides the
// front side under COUNTER_CLOCKWISE + the projection Y flip - known-good, do
// not reorder), the texture face, and whether it is a side face (V flip).
struct FaceDef {
    int nx, ny, nz;
    int corner[4][3];
    Face face;
    bool side;
    float shade;
};

const FaceDef kFaces[6] = {
    { 1, 0, 0, {{1,0,1},{1,0,0},{1,1,0},{1,1,1}}, Face::PosX, true,  0.80f },
    {-1, 0, 0, {{0,0,0},{0,0,1},{0,1,1},{0,1,0}}, Face::NegX, true,  0.80f },
    { 0, 1, 0, {{0,1,1},{1,1,1},{1,1,0},{0,1,0}}, Face::PosY, false, 1.00f },
    { 0,-1, 0, {{0,0,0},{1,0,0},{1,0,1},{0,0,1}}, Face::NegY, false, 0.55f },
    { 0, 0, 1, {{0,0,1},{1,0,1},{1,1,1},{0,1,1}}, Face::PosZ, true,  0.90f },
    { 0, 0,-1, {{1,0,0},{0,0,0},{0,1,0},{1,1,0}}, Face::NegZ, true,  0.90f },
};

// Ambient occlusion for one face corner: look at the three blocks touching that
// corner in the layer just in front of the face. 3 = open, 0 = fully boxed in.
inline int cornerAo(const PaddedBlocks& blocks, int bx, int by, int bz,
                    const FaceDef& f, const int c[3]) {
    int off[3] = { 0, 0, 0 };
    int tangent[2], t = 0;
    const int n[3] = { f.nx, f.ny, f.nz };
    for (int k = 0; k < 3; k++) {
        if (n[k] != 0) off[k] = n[k];
        else { off[k] = 0; tangent[t++] = k; }
    }
    int du[3] = { 0, 0, 0 }, dv[3] = { 0, 0, 0 };
    du[tangent[0]] = c[tangent[0]] ? 1 : -1;
    dv[tangent[1]] = c[tangent[1]] ? 1 : -1;
    auto s = [&](const int* a, const int* b) {
        return blocks.solid(bx + off[0] + a[0] + b[0], by + off[1] + a[1] + b[1], bz + off[2] + a[2] + b[2]);
    };
    const int zero[3] = { 0, 0, 0 };
    const bool side1 = s(du, zero), side2 = s(dv, zero), corner = s(du, dv);
    if (side1 && side2) return 0;
    return 3 - (side1 + side2 + corner);
}

} // namespace

void generateChunkMesh(const PaddedBlocks& blocks,
                       std::vector<Vertex>& outVertices,
                       std::vector<uint32_t>& outIndices) {
    outVertices.clear();
    outIndices.clear();

    // Pass 1: count visible faces so each vector allocates exactly once.
    size_t faceCount = 0;
    for (int x = 0; x < CHUNK_SIZE; x++)
        for (int y = 0; y < CHUNK_SIZE; y++)
            for (int z = 0; z < CHUNK_SIZE; z++) {
                if (!blocks.solid(x, y, z)) continue;
                for (const FaceDef& f : kFaces) faceCount += !blocks.solid(x + f.nx, y + f.ny, z + f.nz);
            }
    outVertices.reserve(faceCount * 4);
    outIndices.reserve(faceCount * 6);

    // Pass 2: emit the geometry.
    for (int x = 0; x < CHUNK_SIZE; x++) {
        for (int y = 0; y < CHUNK_SIZE; y++) {
            for (int z = 0; z < CHUNK_SIZE; z++) {
                const uint8_t id = blocks.at(x, y, z);
                if (id == 0) continue;

                for (const FaceDef& f : kFaces) {
                    if (blocks.solid(x + f.nx, y + f.ny, z + f.nz)) continue; // hidden

                    const uint32_t layer = blockLayer(id, f.face);
                    const float shade = kBakedShading ? f.shade : 1.0f;
                    // Side faces flip V: image row 0 is the TOP of a texture.
                    const float vLow  = f.side ? 1.0f : 0.0f;
                    const float vHigh = f.side ? 0.0f : 1.0f;
                    const float us[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
                    const float vs[4] = { vLow, vLow, vHigh, vHigh };

                    int ao[4];
                    const uint32_t base = static_cast<uint32_t>(outVertices.size());
                    for (int i = 0; i < 4; i++) {
                        ao[i] = kBakedShading ? cornerAo(blocks, x, y, z, f, f.corner[i]) : 3;
                        const float lit = shade * kAoBrightness[ao[i]];
                        outVertices.push_back({
                            glm::vec3(x + f.corner[i][0], y + f.corner[i][1], z + f.corner[i][2]),
                            glm::vec3(lit), { us[i], vs[i] }, layer });
                    }

                    // Split along the diagonal joining the BRIGHTER pair, so a
                    // single dark corner becomes one small dark triangle.
                    if (ao[0] + ao[2] >= ao[1] + ao[3]) {
                        const uint32_t q[6] = { base, base + 1, base + 2, base + 2, base + 3, base };
                        outIndices.insert(outIndices.end(), q, q + 6);
                    } else {
                        const uint32_t q[6] = { base + 1, base + 2, base + 3, base + 3, base, base + 1 };
                        outIndices.insert(outIndices.end(), q, q + 6);
                    }
                }
            }
        }
    }
}

void generateChunkMesh(const Chunk& chunk,
                       std::vector<Vertex>& outVertices,
                       std::vector<uint32_t>& outIndices) {
    const Chunk* hood[27] = {};
    hood[13] = &chunk;
    PaddedBlocks padded;
    fillPadded(padded, hood);
    generateChunkMesh(padded, outVertices, outIndices);
}
