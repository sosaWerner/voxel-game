# KNOWN ISSUES

- Phase 1 verified only on llvmpipe; test on the real GPU (and resize the window) before trusting it.
- Single mesh / single hardcoded chunk; `MeshBuffers` throws on an empty mesh (fixed in Phase 2a).
- Pipeline has no push constants yet (needed for per-chunk origin).
- `endSingleTimeCommands` uses `vkQueueWaitIdle` (fine for setup, not for streaming; Phase 2b batches uploads).
- No debug messenger: validation output goes to stderr only through the default handler.
- Doc contradictions in the lore files are still unresolved and need your decision.
