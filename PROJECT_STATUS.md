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

## Next
Phase 2a: chunk-origin push constant, per-chunk mesh registry with frame-in-flight-safe deferred destruction, empty-mesh handling.
