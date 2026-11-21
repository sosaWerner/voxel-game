#include "Blocks.h"
#include <array>
#include <stdexcept>

namespace {

// Tile order defines the texture-array layers. Append only: reordering
// changes every block's layer (the BlockDef table below indexes into this).
enum Tile : uint32_t {
    T_GrassTop,
    T_GrassSide,   // dirt with a grass fringe along the top edge (built at load time)
    T_Dirt,
    T_Stone,
    T_Sand,
    T_Planks,
    T_WidePlanks,
    T_Timber,
    T_RoofRed,
    T_RoofGrey,
    T_Thatch,
    T_SandTiles,
    T_Window,
    T_Count
};

const std::vector<TileSource> kTiles = {
    /* T_GrassTop  */ { "grass_top",   "floor_ground_grass.png",            nullptr },
    /* T_GrassSide */ { "grass_side",  "floor_ground_dirt.png",             "floor_ground_grass.png" },
    /* T_Dirt      */ { "dirt",        "floor_ground_dirt.png",             nullptr },
    /* T_Stone     */ { "stone",       "floor_stone_pattern_small.png",     nullptr },
    /* T_Sand      */ { "sand",        "floor_ground_sand.png",             nullptr },
    /* T_Planks    */ { "planks",      "floor_wood_planks.png",             nullptr },
    /* T_WidePlanks*/ { "wide_planks", "floor_wood_planks_wide.png",        nullptr },
    /* T_Timber    */ { "timber",      "timber_square_planks.png",          nullptr },
    /* T_RoofRed   */ { "roof_red",    "roof_clay_red_center.png",          nullptr },
    /* T_RoofGrey  */ { "roof_grey",   "roof_clay_grey_center.png",         nullptr },
    /* T_Thatch    */ { "thatch",      "roof_thatch_center.png",            nullptr },
    /* T_SandTiles */ { "sand_tiles",  "floor_tiles_sand_small.png",        nullptr },
    /* T_Window    */ { "window",      "window_square_divided_lit.png",     nullptr },
};
static_assert(T_Count == 13, "kTiles must have one entry per Tile enumerator");

struct BlockDef {
    const char* name;
    Tile top, bottom, side;
};

// Indexed by block ID (see Block:: enum).
constexpr std::array<BlockDef, Block::Count> kBlocks = {{
    /* Air          */ { "air",           T_Dirt,      T_Dirt,    T_Dirt      }, // never meshed
    /* Grass        */ { "grass",         T_GrassTop,  T_Dirt,    T_GrassSide },
    /* Dirt         */ { "dirt",          T_Dirt,      T_Dirt,    T_Dirt      },
    /* Stone        */ { "stone",         T_Stone,     T_Stone,   T_Stone     },
    /* Sand         */ { "sand",          T_Sand,      T_Sand,    T_Sand      },
    /* Planks       */ { "planks",        T_Planks,    T_Planks,  T_Planks    },
    /* WidePlanks   */ { "wide planks",   T_WidePlanks,T_WidePlanks,T_WidePlanks },
    /* TimberFrame  */ { "timber frame",  T_Timber,    T_Timber,  T_Timber    },
    /* RoofClayRed  */ { "red clay roof", T_RoofRed,   T_RoofRed, T_RoofRed   },
    /* RoofClayGrey */ { "grey clay roof",T_RoofGrey,  T_RoofGrey,T_RoofGrey  },
    /* Thatch       */ { "thatch",        T_Thatch,    T_Thatch,  T_Thatch    },
    /* SandTiles    */ { "sand tiles",    T_SandTiles, T_SandTiles,T_SandTiles },
    /* LitWindow    */ { "lit window",    T_Window,    T_Window,  T_Window    },
}};

} // namespace

const std::vector<TileSource>& tileSources() { return kTiles; }

uint32_t blockLayer(uint8_t block, Face face) {
    if (block >= Block::Count) throw std::out_of_range("blockLayer: unknown block id");
    const BlockDef& def = kBlocks[block];
    switch (face) {
        case Face::PosY: return def.top;
        case Face::NegY: return def.bottom;
        default:         return def.side;
    }
}

const char* blockName(uint8_t block) {
    return block < Block::Count ? kBlocks[block].name : "unknown";
}
