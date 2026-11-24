# World generation (ground only)

Code: `src/Noise.h`, `src/WorldGen.h/.cpp`. Tool: `worldmap`. Tests: `voxel_tests`.
Trees, foliage, flowers, herbs, mushrooms and water are NOT here yet; they come as later passes
that read `TerrainGenerator::sample()` / `heightAt()` / `surfaceBlock()`.

## How it works
Every column's height is a pure function of (seed, x, z): chunks can generate in any order, on any
thread, and always agree at their borders.

| Landform | How it is made |
|---|---|
| Lowlands / highlands | Broad low-frequency noise (period ~260 blocks) around a base height of 22 |
| Rolling hills | Mid-frequency noise (~45 blocks); livelier in uplands |
| Foothills | A slow "range" noise passed through a soft threshold gives a wide uplift zone that ramps into mountains |
| Mountains | Inside the range core, ridged noise (sharp crests, ~70 blocks) adds up to 34 blocks |
| Craters | One optional crater per 160-block grid cell: flattened ground, a bowl, a raised rim. Not placed in the mountain core |
| Domain warp | Positions are bent by noise so nothing lines up with the axes |

Ground cover (`coverFor`): scorched stone in crater bowls; bare stone on peaks (height >= 46) and cliffs
(slope >= 3); sand in hot dry regions (desert) and low shore areas (reserved for the water pass);
otherwise grass over 3 blocks of dirt; stone below. Heights are clamped to 2..61 (the world is 64 blocks tall).

Noise is deterministic across platforms: integer hash plus a fixed gradient table, no `std::shuffle`,
no `rand()`, so a seed gives the same world everywhere.

## Tuning
All knobs are in `TerrainParams` (WorldGen.h): scales, mountain height, foothill lift, crater size/chance,
sea level. Preview without a GPU:

    ./build/worldmap map.ppm 1337 768 4        # seed, size px, blocks per pixel [, centreX, centreZ]

Run the game with `--seed N` and `--cam x,y,z,yaw,pitch`. Ctrl = 5x camera speed.

## Open design questions (need your decision)
- **Lore:** `world_lore.md` says each race is dominant somewhere (dragons own mountains, elves forests,
  leviathans oceans). The landform types here (mountains, forests-to-be, craters, deserts) could map to
  those homelands. I have NOT decided any mapping; it is a lore choice.
- Craters: natural impact scars, ruins of something from the Great Fracture, or just scenery?
- Biome list beyond grass/sand/rock (snow, swamp, tundra) and the tiles they need (not in the Kenney set yet).
