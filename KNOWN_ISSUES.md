# KNOWN ISSUES

- Phase 1 verified only on llvmpipe; test on the real GPU (and resize the window) before trusting it.
- Chunk borders still emit internal faces (`Chunk::isSolid` is false out of bounds): visible as seams once chunks touch vertically/horizontally. Phase 2b.
- Each mesh upload blocks on `vkQueueWaitIdle`; replacing many meshes per frame will hitch. Phase 2b.
- `ChunkMeshes` is main-thread only and uses one draw call per chunk (no frustum culling yet).
- Deferred-destruction correctness could not be confirmed by validation on llvmpipe (see PROJECT_STATUS.md).
- No debug messenger: validation output goes to stderr only through the default handler.
- Doc contradictions in the lore files are still unresolved and need your decision.
