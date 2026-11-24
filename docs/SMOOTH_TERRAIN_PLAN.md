# Smooth terrain plan (hybrid marching cubes)

Status: DESIGN ONLY. Nothing here is implemented. It lands in the procedural-world phase,
after Phases 2b/2c (done) so it can reuse the threaded chunk pipeline.

## Goal
Natural terrain (hills, caves, cliffs) as a smooth surface from a density field, while
buildings and crafted/placed blocks stay blocky and keep using the block texture array.

## Why hybrid
Block IDs, texture layers, block break/place, crafting and the cottage all assume cubes.
Smooth-only would rewrite all of that. Hybrid keeps them and adds a second mesher.

## Data model
- A chunk keeps `blocks[8][8][8]` and gains an optional terrain density field (one signed
  8-bit value per sample, 9^3 samples so neighbours share edge samples) plus a material id.
- A cell is BLOCK if its block id != 0, otherwise it is part of the smooth surface.
- Block cells count as fully solid in the density field, so terrain meets buildings cleanly.
- `PaddedBlocks` already gives the mesher a one-cell border from neighbours; the same idea
  is extended to padded density so chunk borders have no cracks.

## Meshing
- New `TerrainMesher` next to the block mesher; the ChunkManager mesh job runs both and
  merges into one `MeshUpdate` per chunk (or two draw ranges). Same threading, tickets and
  upload path as today, so no new safety work.
- Algorithm: marching cubes (as requested). Surface Nets is a cheaper alternative with
  smoother quads; the mesher interface is kept swappable so we can compare.
- LOD seams (Transvoxel) are NOT in v1: fixed view distance first.

## Rendering
- Block faces keep the current vertex format (36 bytes, texture layer per face).
- Terrain gets its own vertex format (position, normal from density gradient, material id)
  and its own pipeline, so the block path is untouched.
- Texturing by triplanar blending of the same texture array (grass/dirt/stone/sand layers),
  weights from the normal. No UVs needed.
- Same push-constant origin and frustum culling.

## Chunk size
8 is small for marching cubes (many tiny meshes, many draw calls). Decide before building:
raise CHUNK_SIZE to 16 (needs tests and a retune of load radius) or batch chunks per draw.

## Gameplay hooks
- Collision samples density (player-physics phase); block cells stay AABB.
- Editing: terraforming adds/subtracts density; placing a block sets a block id.
- Caves, overhangs and water level come free from the 3D field.

## Steps and acceptance
1. Density generator (noise) + unit tests for determinism and border sample agreement.
2. Marching cubes mesher + headless tests: closed surface, no cracks across chunk borders.
3. Terrain pipeline + triplanar shader; screenshot check on software Vulkan, then your GPU.
4. Hybrid rule (block cell overrides density) with the cottage sitting on smooth ground.
5. Collision and terraforming, after the player-physics phase.

## Risks
Two meshers to maintain; chunk-size choice; triplanar cost on weak GPUs; marching-cubes
case tables are long and must be verified, not typed from memory (use a known-good source
and a closed-surface test).
