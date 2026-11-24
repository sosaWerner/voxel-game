# KNOWN ISSUES

- Phase 1 verified only on llvmpipe; test on the real GPU (and resize the window) before trusting it.
- Uploads are batched (one wait per frame) but still stall the queue via `vkQueueWaitIdle`; a fence or transfer queue would remove it.
- `ChunkMeshes` is main-thread only and uses one draw call per chunk (frustum culled).
- Deferred-destruction correctness could not be confirmed by validation on llvmpipe (see PROJECT_STATUS.md).
- No debug messenger: validation output goes to stderr only through the default handler.
- Doc contradictions in the lore files are still unresolved and need your decision.
- Water needs a transparent pass; not rendered yet.
- No log, leaf, snow or ore tiles yet; 64x128 tall Kenney tiles unused (to be split).
- Block texture array verified only on llvmpipe; check on real GPU and after window resize.
- Vertex colour is white; biome tint is future work.
- Trailing-edge chunks keep a mesh built against a neighbour that has since unloaded (by design); invisible at normal view distance.
- Camera far plane is 100 units; load radius 6 chunks x 8 = 48 units. Raise both together.
- `generateTestChunk` is a placeholder generator (flat ground); the ChunkManager takes any thread-safe generator.
- Smooth terrain (marching cubes) is design only: see docs/SMOOTH_TERRAIN_PLAN.md.
