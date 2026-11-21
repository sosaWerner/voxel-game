# LumberJack demo: engine tech cleared for the voxel game

Only engine-level techniques that improve the voxel game, with no lore or design impact.
**No demo code is copied**; techniques are reimplemented for this Vulkan engine.
Non-lore content is in `docs/isolated/LUMBERJACK_QUARANTINE.md`.

## Guardrails
- Engine-only; no content, names, or mechanics from the demo.
- Phase order is unchanged (2b -> 2c -> procedural world -> ...).
- Each adoption must build cleanly, pass validation, and not regress rendering.
- Anything touching design or lore needs your approval first.

## Adoption table
| Technique | Lands in | Status |
|---|---|---|
| Kenney texture pipeline (64x64 tiles, texture array, mipmaps) | Block texture array | **Done** on branch `block-texture-array` (lavapipe-verified) |
| Frustum culling | Phase 2b | Planned |
| Worker-builds / main-uploads with epoch id (fixes use-after-free), ThreadPool + ChunkManager | Phase 2c | Planned |
| Per-frame upload budget | Phase 2b/2c | Planned |
| Portable noise (fbm, domain warp, ridged) and noise -> climate -> biome-classification technique | Procedural world | Planned |
| DynamicFPS fix | Later | Planned |
| Fixed-timestep voxel collision | Player physics | Planned |
| Instanced foliage quads from Kenney sprites | After block textures | Planned |

## Not adopted (demo bugs to avoid)
Static locals surviving world restarts, duplicated biome map, unenforced entity cap,
per-tile draw calls for water, save file that stores only seed/config.
