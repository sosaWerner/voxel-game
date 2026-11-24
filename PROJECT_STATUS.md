# PROJECT STATUS

Last updated: 2026-11-12 (branch `phase1-vma`, uncommitted)

## Phase 1: VMA migration: DONE (verified on software Vulkan only)
- All GPU memory now goes through VMA: buffers (`Buffer`), the block texture, and the swapchain depth image.
- Raw `vkAllocateMemory` / `vkFreeMemory` / `vkMapMemory` / `findMemoryType` no longer exist in `src/`.
- Build: clean, no warnings with `-Wall -Wextra` (Release and Debug).
- Run: render loop starts and runs on llvmpipe (lavapipe) under Xvfb with validation layers ON. 12 s run, no validation messages. 120-frame Debug run exits 0 (VMA leak asserts active).
- NOT verified: real GPU, visual correctness of the frame (nothing was looked at), window resize / swapchain recreation, performance.

## Baseline found
The uploaded files and GitHub `main` ("first commit") were fully raw Vulkan. The "VulkanContext/Buffers converted, Texture mid-migration" state from the checklist was not present in either, so the migration was done from that baseline. If you have local converted files, diff them against this branch.

## Phase 2a: per-chunk meshes: DONE (software Vulkan only)
- `ChunkCoord` + `chunkOrigin()`; meshes stay in chunk-local space and the origin is added in the vertex shader via a 12-byte vertex-stage push constant (`ChunkPushConstants`).
- `ChunkMeshes` (src/ChunkMeshes.*): one `MeshBuffers` per chunk. Replacing/removing a mesh parks the old one in a retired list; it is freed only when `frameCounter >= retiredAt + MAX_FRAMES_IN_FLIGHT`.
- Empty meshes never allocate GPU buffers (and clear any previous mesh for that chunk).
- Renderer API: `setChunkMesh`, `removeChunkMesh`; the Renderer no longer takes vertex/index vectors.
- Test world in main.cpp: 3x3 platform chunks + one all-air chunk.
- Verified on llvmpipe, validation ON: normal run, and a 600-frame Debug stress (replace one chunk every frame, cycle another through mesh/empty/removed): exit 0, no validation messages, retired list peaked at 6.
- Caveat: deliberately freeing meshes early (no deferral) did NOT trigger validation errors on llvmpipe, so that stress test cannot prove the deferral is necessary. The safety argument is the fence reasoning in ChunkMeshes.h. Re-check on a real GPU.

## Next
Phase 2b: neighbour-aware meshing (no internal faces at chunk borders), batched uploads (no per-mesh vkQueueWaitIdle).

## Block texture array: IMPLEMENTED (software Vulkan only; uncommitted work on branch `block-texture-array`)
- 13 block tiles from Kenney textures in a 64x64 `sampler2DArray` with CPU mipmaps; per-vertex layer index.
- Grass side tile is built at load time (dirt + ragged grass fringe).
- Verified: Release+Debug build, 0 validation errors, clean 200-frame shutdown, screenshots correct on lavapipe.
- Not verified: real GPU, window resize, performance.
- Demo content isolated: see `docs/isolated/LUMBERJACK_QUARANTINE.md`; adopted tech: `docs/LUMBERJACK_ADOPTED.md`.

## Phase 2b: neighbour-aware meshing: DONE (software Vulkan + headless tests)
- Mesher works on `PaddedBlocks` (chunk + 1-block border from neighbours): faces between touching chunks are gone, so the chunk-border seams are fixed.
- Baked shading: per-face directional factor x per-vertex ambient occlusion, quads split along the better diagonal. Constant `kBakedShading` in Chunk.cpp turns it off.
- Frustum culling per chunk (Frustum.h), drawn count shown in the window title.
- Batched uploads: `ChunkMeshes::setBatch` uses one staging buffer and one submit/wait per frame (was one wait per buffer). Still a queue wait; fine for now.

## Phase 2c: ThreadPool + ChunkManager: DONE (software Vulkan + headless tests)
- Chunks stream around the camera (radius 6, y 0..1). Generation and meshing run on worker threads; only the main thread touches chunks and the GPU.
- Tickets drop stale results (unloaded/reloaded/changed chunks). Neighbour changes remesh affected chunks; the old GPU mesh stays until the new one is ready.
- Nearest-first dispatch, in-flight limit, per-frame upload budget (8).
- Tests (`voxel_tests`): mesher unit tests; streaming with out-of-order jobs, movement and teleports; every interior mesh equals a single-thread reference; shutdown with jobs in flight x60; throwing generator. Passed in Release, AddressSanitizer and ThreadSanitizer builds.
- Not verified: real GPU, performance numbers (sandbox has 2 cores), window resize.

## Procedural ground: IMPLEMENTED (branch `phase3-worldgen`; software Vulkan + headless tests)
- Landforms: lowlands, rolling hills, foothills, mountain ranges, craters, desert/shore sand, bare rock on peaks and cliffs. See `docs/WORLDGEN.md`.
- World is 64 blocks tall (8 chunks), view radius 10 chunks (80 blocks), far plane 300. `--seed` and `--cam` options; Ctrl = 5x speed.
- `worldmap` tool renders a top-down map without a GPU. Generation costs about 70-150 us per chunk.
- Tests: determinism, border agreement with `heightAt`, no floating blocks, landforms present, crater bowl+rim, streaming on real terrain. Pass in Release, ASan and TSan.
- Screenshot on software Vulkan shows streamed mountain terrain rendering; not run on a real GPU.
- Not done: water, trees, foliage, flowers, herbs, mushrooms, caves, biome tints.

## Next
Surface features pass (trees, foliage, flowers, herbs, mushrooms) and water, then player physics + block editing (`docs/SMOOTH_TERRAIN_PLAN.md` for the optional smooth terrain).
