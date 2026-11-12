// Pipeline.h - everything that describes HOW things are drawn and doesn't
// change with window size: render pass, descriptor-set layout, pipeline
// layout, and the graphics pipeline (including loading the SPIR-V shaders).
#pragma once
#include "Common.h"
#include "VulkanContext.h"

// Per-draw data pushed with vkCmdPushConstants (vertex stage). 12 bytes, well
// under the 128-byte minimum guaranteed by Vulkan. Must match the shader.
struct ChunkPushConstants {
    glm::vec3 origin; // chunk's world-space min corner
};

class Pipeline {
public:
    Pipeline(const VulkanContext& ctx, VkFormat colorFormat, VkFormat depthFormat);
    ~Pipeline();

    Pipeline(const Pipeline&) = delete;
    Pipeline& operator=(const Pipeline&) = delete;

    VkRenderPass renderPass() const { return renderPass_; }
    VkDescriptorSetLayout descriptorSetLayout() const { return descriptorSetLayout_; }
    VkPipelineLayout layout() const { return pipelineLayout_; }
    VkPipeline handle() const { return graphicsPipeline_; }

private:
    void createRenderPass(VkFormat colorFormat, VkFormat depthFormat);
    void createDescriptorSetLayout();
    void createGraphicsPipeline();
    void cleanup(); // safe on a half-built object

    const VulkanContext& ctx_;
    VkRenderPass renderPass_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout descriptorSetLayout_ = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    VkPipeline graphicsPipeline_ = VK_NULL_HANDLE;
};
