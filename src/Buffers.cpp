#include "Buffers.h"
#include <cstring>
#include <stdexcept>
#include <utility>

// ---- Buffer (RAII) ---------------------------------------------------------

void Buffer::destroy() {
    if (allocator_ != VK_NULL_HANDLE && buffer_ != VK_NULL_HANDLE) {
        vmaDestroyBuffer(allocator_, buffer_, allocation_); // frees + unmaps
    }
    allocator_ = VK_NULL_HANDLE;
    buffer_ = VK_NULL_HANDLE;
    allocation_ = VK_NULL_HANDLE;
    size_ = 0;
    mapped_ = nullptr;
}

void Buffer::swap(Buffer& other) noexcept {
    std::swap(allocator_, other.allocator_);
    std::swap(buffer_, other.buffer_);
    std::swap(allocation_, other.allocation_);
    std::swap(size_, other.size_);
    std::swap(mapped_, other.mapped_);
}

void Buffer::write(const void* data, VkDeviceSize bytes, VkDeviceSize offset) {
    if (!mapped_) throw std::logic_error("Buffer::write on a buffer that is not host-mapped!");
    if (offset + bytes > size_) throw std::out_of_range("Buffer::write out of range!");
    std::memcpy(static_cast<char*>(mapped_) + offset, data, static_cast<size_t>(bytes));
    // No-op on coherent memory; required on non-coherent memory.
    vmaFlushAllocation(allocator_, allocation_, offset, bytes);
}

// ---- Generic creation ------------------------------------------------------

Buffer createBuffer(const VulkanContext& ctx, VkDeviceSize size,
                    VkBufferUsageFlags usage, BufferMemory memory) {
    VkBufferCreateInfo bufferInfo{};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    bufferInfo.usage = usage;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VmaAllocationCreateInfo allocInfo{};
    if (memory == BufferMemory::HostMapped) {
        allocInfo.usage = VMA_MEMORY_USAGE_AUTO;
        allocInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                          VMA_ALLOCATION_CREATE_MAPPED_BIT;
    } else {
        allocInfo.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    }

    VkBuffer buffer = VK_NULL_HANDLE;
    VmaAllocation allocation = VK_NULL_HANDLE;
    VmaAllocationInfo resultInfo{};
    if (vmaCreateBuffer(ctx.allocator, &bufferInfo, &allocInfo, &buffer, &allocation,
                        &resultInfo) != VK_SUCCESS) {
        throw std::runtime_error("Failed to create buffer!");
    }
    return Buffer(ctx.allocator, buffer, allocation, size, resultInfo.pMappedData);
}

// ---- One-shot command buffers ---------------------------------------------

VkCommandBuffer beginSingleTimeCommands(const VulkanContext& ctx) {
    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandPool = ctx.commandPool;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer;
    vkAllocateCommandBuffers(ctx.device, &allocInfo, &commandBuffer);

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(commandBuffer, &beginInfo);
    return commandBuffer;
}

void endSingleTimeCommands(const VulkanContext& ctx, VkCommandBuffer commandBuffer) {
    vkEndCommandBuffer(commandBuffer);

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;

    vkQueueSubmit(ctx.graphicsQueue, 1, &submitInfo, VK_NULL_HANDLE);
    vkQueueWaitIdle(ctx.graphicsQueue); // fine for one-off setup transfers

    vkFreeCommandBuffers(ctx.device, ctx.commandPool, 1, &commandBuffer);
}

void copyBuffer(const VulkanContext& ctx, VkBuffer src, VkBuffer dst, VkDeviceSize size) {
    VkCommandBuffer cmd = beginSingleTimeCommands(ctx);
    VkBufferCopy region{};
    region.size = size;
    vkCmdCopyBuffer(cmd, src, dst, 1, &region);
    endSingleTimeCommands(ctx, cmd);
}

// ---- Device-local upload via staging --------------------------------------

Buffer createDeviceLocalBuffer(const VulkanContext& ctx, const void* data,
                               VkDeviceSize size, VkBufferUsageFlags usage) {
    // 1. Staging: CPU-writable memory, only used as the copy source.
    Buffer staging = createBuffer(ctx, size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                  BufferMemory::HostMapped);
    staging.write(data, size);

    // 2. Final buffer: GPU-only memory (fastest for the GPU to read).
    Buffer result = createBuffer(ctx, size, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                 BufferMemory::DeviceLocal);

    // 3. Copy, then `staging` frees itself when this function returns.
    copyBuffer(ctx, staging.handle(), result.handle(), size);
    return result;
}

// ---- MeshBuffers -----------------------------------------------------------

MeshBuffers::MeshBuffers(const VulkanContext& ctx,
                         const std::vector<Vertex>& vertices,
                         const std::vector<uint32_t>& indices) {
    if (vertices.empty() || indices.empty()) {
        throw std::runtime_error("Cannot create GPU buffers for an empty mesh!");
    }
    vertex_ = createDeviceLocalBuffer(ctx, vertices.data(),
        sizeof(Vertex) * vertices.size(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    index_ = createDeviceLocalBuffer(ctx, indices.data(),
        sizeof(uint32_t) * indices.size(), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
    indexCount_ = static_cast<uint32_t>(indices.size());
}

// ---- UniformBuffers --------------------------------------------------------

UniformBuffers::UniformBuffers(const VulkanContext& ctx) {
    buffers_.reserve(MAX_FRAMES_IN_FLIGHT);

    for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
        buffers_.push_back(createBuffer(ctx, sizeof(UniformBufferObject),
            VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, BufferMemory::HostMapped));
    }
}

void UniformBuffers::update(size_t frame, const UniformBufferObject& ubo) {
    buffers_[frame].write(&ubo, sizeof(ubo)); // buffers stay mapped for their whole life
}
