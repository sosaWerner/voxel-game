// Buffers.h - GPU buffers. One generic createBuffer() that every buffer type
// goes through, plus the vertex/index (MeshBuffers) and uniform
// (UniformBuffers) buffers built on top of it, and the one-shot command
// helpers used for CPU->GPU copies.
#pragma once
#include "Common.h"
#include "Chunk.h"
#include "VulkanContext.h"
#include <vector>

// RAII owner of a VkBuffer + its VkDeviceMemory. Move-only: it frees the
// GPU memory when it goes out of scope, so it can never be forgotten.
class Buffer {
public:
    Buffer() = default;
    Buffer(VkDevice device, VkBuffer buffer, VkDeviceMemory memory, VkDeviceSize size)
        : device_(device), buffer_(buffer), memory_(memory), size_(size) {}
    ~Buffer() { destroy(); }

    Buffer(const Buffer&) = delete;
    Buffer& operator=(const Buffer&) = delete;
    Buffer(Buffer&& other) noexcept { swap(other); }
    Buffer& operator=(Buffer&& other) noexcept {
        if (this != &other) { destroy(); swap(other); }
        return *this;
    }

    VkBuffer handle() const { return buffer_; }
    VkDeviceMemory memory() const { return memory_; }
    VkDeviceSize size() const { return size_; }

private:
    void destroy();
    void swap(Buffer& other) noexcept;

    VkDevice device_ = VK_NULL_HANDLE;
    VkBuffer buffer_ = VK_NULL_HANDLE;
    VkDeviceMemory memory_ = VK_NULL_HANDLE;
    VkDeviceSize size_ = 0;
};

// THE generic buffer creator: create buffer -> query requirements -> pick
// memory type -> allocate -> bind. Everything below is built on this.
Buffer createBuffer(const VulkanContext& ctx, VkDeviceSize size,
                    VkBufferUsageFlags usage, VkMemoryPropertyFlags properties);

// One-shot command buffers for setup-time transfers (blocks until done).
VkCommandBuffer beginSingleTimeCommands(const VulkanContext& ctx);
void endSingleTimeCommands(const VulkanContext& ctx, VkCommandBuffer commandBuffer);

void copyBuffer(const VulkanContext& ctx, VkBuffer src, VkBuffer dst, VkDeviceSize size);

// Uploads `data` into fast GPU-only memory via a temporary staging buffer.
// `usage` is e.g. VERTEX_BUFFER_BIT; TRANSFER_DST is added automatically.
Buffer createDeviceLocalBuffer(const VulkanContext& ctx, const void* data,
                               VkDeviceSize size, VkBufferUsageFlags usage);

// The vertex + index buffer for one mesh.
class MeshBuffers {
public:
    MeshBuffers(const VulkanContext& ctx,
                const std::vector<Vertex>& vertices,
                const std::vector<uint32_t>& indices);

    VkBuffer vertexBuffer() const { return vertex_.handle(); }
    VkBuffer indexBuffer() const { return index_.handle(); }
    uint32_t indexCount() const { return indexCount_; }

private:
    Buffer vertex_;
    Buffer index_;
    uint32_t indexCount_ = 0;
};

// This struct's memory layout must match the shader's `uniform` block
// exactly. glm::mat4 already matches GLSL's mat4; vec3 would need care.
struct UniformBufferObject {
    glm::mat4 model;
    glm::mat4 view;
    glm::mat4 proj;
};

// One persistently-mapped uniform buffer per frame-in-flight. Separate
// buffers matter because frame N+1 may start writing the camera matrix while
// the GPU is still reading frame N's copy.
class UniformBuffers {
public:
    explicit UniformBuffers(const VulkanContext& ctx);

    VkBuffer buffer(size_t frame) const { return buffers_[frame].handle(); }
    void update(size_t frame, const UniformBufferObject& ubo);

private:
    std::vector<Buffer> buffers_;
    std::vector<void*> mapped_; // stays mapped for the buffer's whole life
};
