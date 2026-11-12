#include "Buffers.h"
#include <cstring>
#include <stdexcept>
#include <utility>

// ---- Buffer (RAII) ---------------------------------------------------------

void Buffer::destroy() {
    if (device_ != VK_NULL_HANDLE) {
        vkDestroyBuffer(device_, buffer_, nullptr);
        vkFreeMemory(device_, memory_, nullptr); // also unmaps if it was mapped
    }
    device_ = VK_NULL_HANDLE;
    buffer_ = VK_NULL_HANDLE;
    memory_ = VK_NULL_HANDLE;
    size_ = 0;
}

void Buffer::swap(Buffer& other) noexcept {
    std::swap(device_, other.device_);
    std::swap(buffer_, other.buffer_);
    std::swap(memory_, other.memory_);
    std::swap(size_, other.size_);
}

// ---- Generic creation ------------------------------------------------------

Buffer createBuffer(const VulkanContext& ctx, VkDeviceSize size,
                    VkBufferUsageFlags usage, VkMemoryPropertyFlags properties) {
    VkBufferCreateInfo bufferInfo{};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    bufferInfo.usage = usage;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkBuffer buffer;
    if (vkCreateBuffer(ctx.device, &bufferInfo, nullptr, &buffer) != VK_SUCCESS) {
        throw std::runtime_error("Failed to create buffer!");
    }

    VkMemoryRequirements memRequirements;
    vkGetBufferMemoryRequirements(ctx.device, buffer, &memRequirements);

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;

    VkDeviceMemory memory;
    try {
        allocInfo.memoryTypeIndex = ctx.findMemoryType(memRequirements.memoryTypeBits, properties);
        if (vkAllocateMemory(ctx.device, &allocInfo, nullptr, &memory) != VK_SUCCESS) {
            throw std::runtime_error("Failed to allocate buffer memory!");
        }
    } catch (...) {
        vkDestroyBuffer(ctx.device, buffer, nullptr); // don't leak the half-made buffer
        throw;
    }

    vkBindBufferMemory(ctx.device, buffer, memory, 0);
    return Buffer(ctx.device, buffer, memory, size);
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
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

    void* mapped;
    vkMapMemory(ctx.device, staging.memory(), 0, size, 0, &mapped);
    std::memcpy(mapped, data, static_cast<size_t>(size));
    vkUnmapMemory(ctx.device, staging.memory());

    // 2. Final buffer: GPU-only memory (fastest for the GPU to read).
    Buffer result = createBuffer(ctx, size, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                 VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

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
    mapped_.resize(MAX_FRAMES_IN_FLIGHT);

    for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
        buffers_.push_back(createBuffer(ctx, sizeof(UniformBufferObject),
            VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT));
        vkMapMemory(ctx.device, buffers_[i].memory(), 0, sizeof(UniformBufferObject), 0, &mapped_[i]);
    }
}

void UniformBuffers::update(size_t frame, const UniformBufferObject& ubo) {
    std::memcpy(mapped_[frame], &ubo, sizeof(ubo));
}
