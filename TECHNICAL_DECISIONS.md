# TECHNICAL DECISIONS

## VMA (Vulkan Memory Allocator) 3.5.0
- Vendored as `external/vk_mem_alloc.h` (single header, works the same on Manjaro without extra packages). Implementation compiled once in `src/VmaImpl.cpp`. `external/` is a SYSTEM include dir so its warnings stay out of our output.
- `VmaAllocator` lives in `VulkanContext`: created right after the logical device, destroyed right before it. Anything holding VMA memory must die before the context (Renderer already declares `ctx_` first, so it is destroyed last).
- `Buffer` = VkBuffer + VmaAllocation (move-only). `BufferMemory::DeviceLocal` -> `VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE`. `BufferMemory::HostMapped` -> `AUTO` + `HOST_ACCESS_SEQUENTIAL_WRITE | MAPPED`. `Buffer::write()` memcpy + `vmaFlushAllocation` (correct on non-coherent memory).
- Depth image uses `DEDICATED_MEMORY_BIT` (large, recreated on resize).
- Vulkan API version stays 1.0.

## Per-chunk meshes (Phase 2a)
- Meshes are chunk-local; position comes from a vertex-stage push constant (vec3 origin) so moving/streaming a chunk never re-meshes it. Chosen over a per-chunk UBO/dynamic offset: simplest, no descriptor churn.
- Deferred destruction keyed on a monotonically increasing submitted-frame counter, not on fences per mesh: a mesh retired at frame N is freed at frame >= N + MAX_FRAMES_IN_FLIGHT (conservative by one frame).
- New mesh is built before the old one is retired, so a failed upload leaves the chunk unchanged.
- Empty meshes: the registry treats them as "no mesh"; `MeshBuffers` still throws on empty as an invariant check.

## Block texture array
- One `sampler2DArray`, 64x64 layers, mip chain generated on CPU in linear light; NEAREST mag / LINEAR min+mip, anisotropy up to 8 if supported.
- Layer index is a `uint32` vertex attribute passed `flat` to the fragment shader (vertex is 36 bytes).
- Side faces flip V (image row 0 is the top).
- Grass-side tile is composed at load: Kenney `*_overlay` tiles are full-tile frames and unusable for this.
- Layer count must stay <= `maxImageArrayLayers` (guaranteed >= 256).
- Textures are Kenney CC0.
