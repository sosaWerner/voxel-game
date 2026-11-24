#include "Renderer.h"

#include <array>
#include <iostream>
#include <stdexcept>
#include <string>

// ASSET_DIR is injected by CMake (see CMakeLists.txt).

// ---- FrameSync -------------------------------------------------------------

FrameSync::FrameSync(VkDevice device, size_t swapChainImageCount) : device_(device) {
    imageAvailable_.assign(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    inFlight_.assign(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);

    try {
        VkSemaphoreCreateInfo semaphoreInfo{};
        semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

        VkFenceCreateInfo fenceInfo{};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT; // first frame must not wait forever

        for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
            if (vkCreateSemaphore(device_, &semaphoreInfo, nullptr, &imageAvailable_[i]) != VK_SUCCESS ||
                vkCreateFence(device_, &fenceInfo, nullptr, &inFlight_[i]) != VK_SUCCESS) {
                throw std::runtime_error("Failed to create synchronization objects for a frame!");
            }
        }
        resizeRenderFinished(swapChainImageCount);
    } catch (...) {
        for (auto s : imageAvailable_) vkDestroySemaphore(device_, s, nullptr);
        for (auto f : inFlight_) vkDestroyFence(device_, f, nullptr);
        destroyRenderFinished();
        throw;
    }
}

FrameSync::~FrameSync() {
    for (auto s : imageAvailable_) vkDestroySemaphore(device_, s, nullptr);
    for (auto f : inFlight_) vkDestroyFence(device_, f, nullptr);
    destroyRenderFinished();
}

void FrameSync::destroyRenderFinished() {
    for (auto s : renderFinished_) vkDestroySemaphore(device_, s, nullptr);
    renderFinished_.clear();
}

void FrameSync::resizeRenderFinished(size_t swapChainImageCount) {
    if (renderFinished_.size() == swapChainImageCount) return; // the usual case

    destroyRenderFinished();
    renderFinished_.assign(swapChainImageCount, VK_NULL_HANDLE);

    VkSemaphoreCreateInfo semaphoreInfo{};
    semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    for (size_t i = 0; i < swapChainImageCount; i++) {
        if (vkCreateSemaphore(device_, &semaphoreInfo, nullptr, &renderFinished_[i]) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create synchronization objects for a frame!");
        }
    }
}

// ---- Renderer: construction / destruction ---------------------------------

Renderer::Renderer(GLFWwindow* window)
    // Initialised in declaration order. Each line depends on the ones above it.
    : window_(window),
      ctx_(window),
      swapChain_(ctx_, window),
      pipeline_(ctx_, swapChain_.imageFormat(), swapChain_.depthFormat()),
      blockTextures_(ctx_, ASSET_DIR),
      chunkMeshes_(ctx_),
      uniforms_(ctx_),
      sync_(ctx_.device, swapChain_.imageCount()) {
    try {
        // Needs the render pass, which only exists once pipeline_ is built.
        swapChain_.createFramebuffers(pipeline_.renderPass());
        createDescriptorSets();
        createCommandBuffers();
    } catch (...) {
        // The destructor won't run for a half-built Renderer, so free the one
        // raw handle that isn't wrapped in its own RAII class.
        vkDestroyDescriptorPool(ctx_.device, descriptorPool_, nullptr);
        throw;
    }
    std::cout << "Renderer ready: " << swapChain_.imageCount() << " swapchain images. Entering render loop.\n";
}

Renderer::~Renderer() {
    // Nothing may still be executing on the GPU while we start destroying.
    vkDeviceWaitIdle(ctx_.device);
    // Destroying the pool frees the descriptor sets allocated from it (same
    // idea as command pool -> command buffers). Everything else is cleaned up
    // by the member destructors, in reverse order of declaration.
    vkDestroyDescriptorPool(ctx_.device, descriptorPool_, nullptr);
}

void Renderer::setChunkMesh(const ChunkCoord& coord, const std::vector<Vertex>& vertices,
                            const std::vector<uint32_t>& indices) {
    chunkMeshes_.set(coord, vertices, indices, frameCounter_);
}

void Renderer::removeChunkMesh(const ChunkCoord& coord) {
    chunkMeshes_.remove(coord, frameCounter_);
}

void Renderer::applyMeshUpdates(std::vector<MeshUpdate>& updates) {
    chunkMeshes_.setBatch(updates, frameCounter_);
}

void Renderer::createDescriptorSets() {
    // --- Pool: where descriptor sets get allocated from ---
    std::array<VkDescriptorPoolSize, 2> poolSizes{};
    poolSizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    poolSizes[0].descriptorCount = MAX_FRAMES_IN_FLIGHT;
    poolSizes[1].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSizes[1].descriptorCount = MAX_FRAMES_IN_FLIGHT;

    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
    poolInfo.pPoolSizes = poolSizes.data();
    poolInfo.maxSets = MAX_FRAMES_IN_FLIGHT;

    if (vkCreateDescriptorPool(ctx_.device, &poolInfo, nullptr, &descriptorPool_) != VK_SUCCESS) {
        throw std::runtime_error("Failed to create descriptor pool!");
    }

    // --- Sets: one per frame-in-flight, each pointing at ITS uniform buffer ---
    std::vector<VkDescriptorSetLayout> layouts(MAX_FRAMES_IN_FLIGHT, pipeline_.descriptorSetLayout());

    VkDescriptorSetAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = descriptorPool_;
    allocInfo.descriptorSetCount = MAX_FRAMES_IN_FLIGHT;
    allocInfo.pSetLayouts = layouts.data();

    descriptorSets_.resize(MAX_FRAMES_IN_FLIGHT);
    if (vkAllocateDescriptorSets(ctx_.device, &allocInfo, descriptorSets_.data()) != VK_SUCCESS) {
        throw std::runtime_error("Failed to allocate descriptor sets!");
    }

    // The texture is the same for every frame, so describe it once.
    VkDescriptorImageInfo imageInfo{};
    imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    imageInfo.imageView = blockTextures_.view();
    imageInfo.sampler = blockTextures_.sampler();

    for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
        VkDescriptorBufferInfo bufferInfo{};
        bufferInfo.buffer = uniforms_.buffer(i);
        bufferInfo.offset = 0;
        bufferInfo.range = sizeof(UniformBufferObject);

        std::array<VkWriteDescriptorSet, 2> writes{};

        writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[0].dstSet = descriptorSets_[i];
        writes[0].dstBinding = 0;
        writes[0].dstArrayElement = 0;
        writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        writes[0].descriptorCount = 1;
        writes[0].pBufferInfo = &bufferInfo;

        writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[1].dstSet = descriptorSets_[i];
        writes[1].dstBinding = 1;
        writes[1].dstArrayElement = 0;
        writes[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[1].descriptorCount = 1;
        writes[1].pImageInfo = &imageInfo;

        vkUpdateDescriptorSets(ctx_.device, static_cast<uint32_t>(writes.size()),
                               writes.data(), 0, nullptr);
    }
}

void Renderer::createCommandBuffers() {
    commandBuffers_.resize(MAX_FRAMES_IN_FLIGHT);

    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = ctx_.commandPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = static_cast<uint32_t>(commandBuffers_.size());

    if (vkAllocateCommandBuffers(ctx_.device, &allocInfo, commandBuffers_.data()) != VK_SUCCESS) {
        throw std::runtime_error("Failed to allocate command buffers!");
    }
}

// ---- Renderer: per-frame work ---------------------------------------------

// Model is identity - the CAMERA moves through the world, the world doesn't move.
void Renderer::updateUniformBuffer(const Camera& camera) {
    const VkExtent2D extent = swapChain_.extent();

    UniformBufferObject ubo{};
    ubo.model = glm::mat4(1.0f);
    ubo.view = camera.getViewMatrix();
    ubo.proj = glm::perspective(glm::radians(45.0f),
        extent.width / static_cast<float>(extent.height), 0.1f, 100.0f);
    ubo.proj[1][1] *= -1; // GLM is OpenGL-style (Y up); Vulkan's clip-space Y points down

    frustum_ = Frustum(ubo.proj * ubo.view);
    uniforms_.update(currentFrame_, ubo);
}

void Renderer::recordCommandBuffer(VkCommandBuffer cmd, uint32_t imageIndex) {
    const VkExtent2D extent = swapChain_.extent();

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    if (vkBeginCommandBuffer(cmd, &beginInfo) != VK_SUCCESS) {
        throw std::runtime_error("Failed to begin recording command buffer!");
    }

    std::array<VkClearValue, 2> clearValues{};
    clearValues[0].color = {{ 0.02f, 0.02f, 0.05f, 1.0f }};
    clearValues[1].depthStencil = { 1.0f, 0 };

    VkRenderPassBeginInfo renderPassInfo{};
    renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    renderPassInfo.renderPass = pipeline_.renderPass();
    renderPassInfo.framebuffer = swapChain_.framebuffer(imageIndex);
    renderPassInfo.renderArea.offset = { 0, 0 };
    renderPassInfo.renderArea.extent = extent;
    renderPassInfo.clearValueCount = static_cast<uint32_t>(clearValues.size());
    renderPassInfo.pClearValues = clearValues.data();

    vkCmdBeginRenderPass(cmd, &renderPassInfo, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_.handle());

    // This frame's descriptor set = this frame's uniform buffer + the texture.
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_.layout(),
                            0, 1, &descriptorSets_[currentFrame_], 0, nullptr);

    VkViewport viewport{};
    viewport.x = 0.0f;
    viewport.y = 0.0f;
    viewport.width = static_cast<float>(extent.width);
    viewport.height = static_cast<float>(extent.height);
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;
    vkCmdSetViewport(cmd, 0, 1, &viewport);

    VkRect2D scissor{};
    scissor.offset = { 0, 0 };
    scissor.extent = extent;
    vkCmdSetScissor(cmd, 0, 1, &scissor);

    lastDrawnChunks_ = chunkMeshes_.draw(cmd, pipeline_.layout(), frustum_); // frustum-culled
    vkCmdEndRenderPass(cmd);

    if (vkEndCommandBuffer(cmd) != VK_SUCCESS) {
        throw std::runtime_error("Failed to record command buffer!");
    }
}

void Renderer::recreateSwapChain() {
    swapChain_.recreate(window_, pipeline_.renderPass());
    // The GPU is idle here (recreate waits), so it's safe to resize the
    // per-image semaphores if the new swapchain has a different image count.
    sync_.resizeRenderFinished(swapChain_.imageCount());
}

void Renderer::drawFrame(const Camera& camera, bool& framebufferResized) {
    VkFence frameFence = sync_.inFlight(currentFrame_);
    vkWaitForFences(ctx_.device, 1, &frameFence, VK_TRUE, UINT64_MAX);
    // Frames older than MAX_FRAMES_IN_FLIGHT are finished now, so meshes
    // retired back then can be freed.
    chunkMeshes_.collectRetired(frameCounter_);

    uint32_t imageIndex;
    VkResult acquireResult = vkAcquireNextImageKHR(ctx_.device, swapChain_.handle(), UINT64_MAX,
                                                   sync_.imageAvailable(currentFrame_),
                                                   VK_NULL_HANDLE, &imageIndex);

    // OUT_OF_DATE: the swapchain can't be used any more (window resized out
    // from under it). Rebuild it and skip this frame entirely.
    if (acquireResult == VK_ERROR_OUT_OF_DATE_KHR) {
        recreateSwapChain();
        return;
    } else if (acquireResult != VK_SUCCESS && acquireResult != VK_SUBOPTIMAL_KHR) {
        throw std::runtime_error("Failed to acquire swap chain image!");
    }

    updateUniformBuffer(camera);

    // Only reset the fence once we're certain we'll submit work this frame -
    // resetting it and then bailing out above would leave it unsignaled
    // forever and deadlock the next wait.
    vkResetFences(ctx_.device, 1, &frameFence);

    VkCommandBuffer cmd = commandBuffers_[currentFrame_];
    vkResetCommandBuffer(cmd, 0);
    recordCommandBuffer(cmd, imageIndex);

    VkSemaphore waitSemaphores[] = { sync_.imageAvailable(currentFrame_) };
    VkPipelineStageFlags waitStages[] = { VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT };
    VkSemaphore signalSemaphores[] = { sync_.renderFinished(imageIndex) };

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.waitSemaphoreCount = 1;
    submitInfo.pWaitSemaphores = waitSemaphores;
    submitInfo.pWaitDstStageMask = waitStages;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmd;
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores = signalSemaphores;

    if (vkQueueSubmit(ctx_.graphicsQueue, 1, &submitInfo, frameFence) != VK_SUCCESS) {
        throw std::runtime_error("Failed to submit draw command buffer!");
    }

    VkSwapchainKHR swapChains[] = { swapChain_.handle() };
    VkPresentInfoKHR presentInfo{};
    presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    presentInfo.waitSemaphoreCount = 1;
    presentInfo.pWaitSemaphores = signalSemaphores;
    presentInfo.swapchainCount = 1;
    presentInfo.pSwapchains = swapChains;
    presentInfo.pImageIndices = &imageIndex;

    VkResult presentResult = vkQueuePresentKHR(ctx_.presentQueue, &presentInfo);

    // SUBOPTIMAL: presentation worked but the surface no longer matches the
    // swapchain exactly - treat it like OUT_OF_DATE or stretching can come
    // back intermittently. `framebufferResized` catches resizes some drivers
    // never report through a result code.
    if (presentResult == VK_ERROR_OUT_OF_DATE_KHR || presentResult == VK_SUBOPTIMAL_KHR || framebufferResized) {
        framebufferResized = false;
        recreateSwapChain();
    } else if (presentResult != VK_SUCCESS) {
        throw std::runtime_error("Failed to present swap chain image!");
    }

    currentFrame_ = (currentFrame_ + 1) % MAX_FRAMES_IN_FLIGHT;
    ++frameCounter_;
}
