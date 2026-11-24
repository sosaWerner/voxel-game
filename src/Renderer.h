// Renderer.h - ties the pieces together and draws frames: owns the Vulkan
// context, swapchain, pipeline, texture, chunk meshes and uniform buffers, plus the
// descriptor sets, command buffers and sync objects that connect them.
#pragma once
#include "Common.h"
#include "Buffers.h"
#include "Camera.h"
#include "Chunk.h"
#include "ChunkMeshes.h"
#include "Frustum.h"
#include "Pipeline.h"
#include "SwapChain.h"
#include "TextureArray.h"
#include "VulkanContext.h"
#include <vector>

// Semaphores + fences that order CPU/GPU/presentation work.
//  - imageAvailable / inFlight: one per frame-in-flight
//  - renderFinished: one per SWAPCHAIN IMAGE (indexed by acquired image)
class FrameSync {
public:
    FrameSync(VkDevice device, size_t swapChainImageCount);
    ~FrameSync();

    FrameSync(const FrameSync&) = delete;
    FrameSync& operator=(const FrameSync&) = delete;

    // Rebuilds the per-image semaphores if the swapchain's image count
    // changed. Only call while the GPU is idle (right after a swapchain recreate).
    void resizeRenderFinished(size_t swapChainImageCount);

    VkSemaphore imageAvailable(size_t frame) const { return imageAvailable_[frame]; }
    VkFence inFlight(size_t frame) const { return inFlight_[frame]; }
    VkSemaphore renderFinished(uint32_t imageIndex) const { return renderFinished_[imageIndex]; }

private:
    void destroyRenderFinished();

    VkDevice device_;
    std::vector<VkSemaphore> imageAvailable_;
    std::vector<VkSemaphore> renderFinished_;
    std::vector<VkFence> inFlight_;
};

class Renderer {
public:
    // Builds the whole renderer (or throws, cleaning up whatever existed).
    explicit Renderer(GLFWwindow* window);
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // World geometry. Meshes are in chunk-local space; the chunk's position
    // comes from `coord`. Replacing/removing is safe while frames are in
    // flight (old buffers are freed later). An empty mesh clears the chunk.
    void setChunkMesh(const ChunkCoord& coord, const std::vector<Vertex>& vertices,
                      const std::vector<uint32_t>& indices);
    void removeChunkMesh(const ChunkCoord& coord);

    // Batched version: one staging buffer and one GPU wait for all updates.
    // Empty updates remove that chunk's mesh. `updates` is consumed.
    void applyMeshUpdates(std::vector<MeshUpdate>& updates);
    uint64_t frameCount() const { return frameCounter_; }
    uint32_t lastDrawnChunks() const { return lastDrawnChunks_; } // after frustum culling
    const ChunkMeshes& chunkMeshes() const { return chunkMeshes_; }

    // Renders and presents one frame. `framebufferResized` is the flag set by
    // the GLFW resize callback; it is cleared once handled.
    void drawFrame(const Camera& camera, bool& framebufferResized);

private:
    void createDescriptorSets();
    void createCommandBuffers();
    void updateUniformBuffer(const Camera& camera);
    void recordCommandBuffer(VkCommandBuffer cmd, uint32_t imageIndex);
    void recreateSwapChain();

    // MEMBER ORDER MATTERS: members are destroyed in REVERSE declaration
    // order, so ctx_ (declared first) is destroyed last, after everything
    // that was created from it.
    GLFWwindow* window_;
    VulkanContext ctx_;
    SwapChain swapChain_;
    Pipeline pipeline_;
    TextureArray blockTextures_;
    ChunkMeshes chunkMeshes_;
    UniformBuffers uniforms_;
    FrameSync sync_;

    VkDescriptorPool descriptorPool_ = VK_NULL_HANDLE;
    std::vector<VkDescriptorSet> descriptorSets_;   // freed with the pool
    std::vector<VkCommandBuffer> commandBuffers_;   // freed with ctx_'s command pool
    uint32_t currentFrame_ = 0;
    Frustum frustum_;               // from the latest camera, used when recording draws
    uint32_t lastDrawnChunks_ = 0;
    uint64_t frameCounter_ = 0; // frames submitted so far (drives deferred mesh destruction)
};
