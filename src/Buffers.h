// Buffers.h - GPU buffers. One generic createBuffer() that every buffer type
// goes through, plus the vertex/index (MeshBuffers) and uniform
// (UniformBuffers) buffers built on top of it, and the one-shot command
// helpers used for CPU->GPU copies.
#pragma once
#include "Common.h"
#include "Chunk.h"
#include "VulkanContext.h"
#include <utility>
#include <vector>

// Where a buffer's memory should live. VMA picks the actual memory type.
enum class BufferMemory {
    DeviceLocal, // GPU-only, fastest to read; fill it via a staging copy
    HostMapped   // CPU-writable and persistently mapped (staging, uniforms)
};

// RAII owner of a VkBuffer + its VmaAllocation. Move-only: it frees the GPU
// memory when it goes out of scope. It must be destroyed BEFORE the
// VulkanContext that owns the VmaAllocator.
class Buffer {
public:
    Buffer() = default;
    Buffer(VmaAllocator allocator, VkBuffer buffer, VmaAllocation allocation,
           VkDeviceSize size, void* mapped)
        : allocator_(allocator), buffer_(buffer), allocation_(allocation),
          size_(size), mapped_(mapped) {}
    ~Buffer() { destroy(); }

    Buffer(const Buffer&) = delete;
    Buffer& operator=(const Buffer&) = delete;
    Buffer(Buffer&& other) noexcept { swap(other); }
    Buffer& operator=(Buffer&& other) noexcept {
        if (this != &other) { destroy(); swap(other); }
        return *this;
    }

    VkBuffer handle() const { return buffer_; }
    VkDeviceSize size() const { return size_; }

    // Persistent CPU pointer; non-null only for BufferMemory::HostMapped.
    void* mapped() const { return mapped_; }

    // Copies `bytes` of `data` into a HostMapped buffer (at `offset`) and
    // flushes, so it is also correct on non-coherent memory.
    void write(const void* data, VkDeviceSize bytes, VkDeviceSize offset = 0);

private:
    void destroy();
    void swap(Buffer& other) noexcept;

    VmaAllocator allocator_ = VK_NULL_HANDLE;
    VkBuffer buffer_ = VK_NULL_HANDLE;
    VmaAllocation allocation_ = VK_NULL_HANDLE;
    VkDeviceSize size_ = 0;
    void* mapped_ = nullptr;
};

// THE generic buffer creator; everything below is built on it.
Buffer createBuffer(const VulkanContext& ctx, VkDeviceSize size,
                    VkBufferUsageFlags usage, BufferMemory memory);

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

    // Wraps buffers that were already created and filled (batched uploads).
    MeshBuffers(Buffer vertex, Buffer index, uint32_t indexCount)
        : vertex_(std::move(vertex)), index_(std::move(index)), indexCount_(indexCount) {}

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
};
