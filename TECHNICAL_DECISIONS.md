# TECHNICAL DECISIONS

## VMA (Vulkan Memory Allocator) 3.5.0
- Vendored as `external/vk_mem_alloc.h` (single header, works the same on Manjaro without extra packages). Implementation compiled once in `src/VmaImpl.cpp`. `external/` is a SYSTEM include dir so its warnings stay out of our output.
- `VmaAllocator` lives in `VulkanContext`: created right after the logical device, destroyed right before it. Anything holding VMA memory must die before the context (Renderer already declares `ctx_` first, so it is destroyed last).
- `Buffer` = VkBuffer + VmaAllocation (move-only). `BufferMemory::DeviceLocal` -> `VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE`. `BufferMemory::HostMapped` -> `AUTO` + `HOST_ACCESS_SEQUENTIAL_WRITE | MAPPED`. `Buffer::write()` memcpy + `vmaFlushAllocation` (correct on non-coherent memory).
- Depth image uses `DEDICATED_MEMORY_BIT` (large, recreated on resize).
- Vulkan API version stays 1.0.
