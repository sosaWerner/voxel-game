// Blocks.h - what block IDs exist and which texture-array layer each face of
// each block uses. Pure data + lookups; nothing here talks to the GPU.
//
// A chunk stores one uint8_t per block; 0 is air. The values below are the
// IDs. Keep Air = 0 and append new blocks before Count.
#pragma once
#include <cstdint>
#include <vector>

namespace Block {
enum : uint8_t {
    Air = 0,
    Grass,
    Dirt,
    Stone,
    Sand,
    Planks,
    WidePlanks,
    TimberFrame,
    RoofClayRed,
    RoofClayGrey,
    Thatch,
    SandTiles,
    LitWindow,
    Count
};
} // namespace Block

enum class Face : uint8_t { PosX, NegX, PosY, NegY, PosZ, NegZ };

// Every layer of the block texture array is TILE_SIZE x TILE_SIZE.
constexpr int TILE_SIZE = 64;

// One layer of the texture array. Layer index == position in tileSources().
struct TileSource {
    const char* name;        // for error messages / debugging
    const char* file;        // PNG in the block texture directory
    const char* fringeFile;  // optional PNG whose texture is laid along the TOP edge
                             // as a ragged fringe (used to build a grass-side tile
                             // from dirt + grass; nullptr = plain tile)
};
const std::vector<TileSource>& tileSources();

// Texture-array layer for one face of a block.
uint32_t blockLayer(uint8_t block, Face face);

const char* blockName(uint8_t block);
inline bool blockIsSolid(uint8_t block) { return block != Block::Air; }
