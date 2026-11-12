// SwapChain.h - everything whose SIZE depends on the window: the swapchain
// itself, its images + views, the depth buffer, and the framebuffers.
// On a window resize only THIS gets rebuilt; the render pass, pipeline and
// buffers survive unchanged.
#pragma once
#include "Common.h"
#include "VulkanContext.h"
#include <vector>

class SwapChain {
public:
    SwapChain(const VulkanContext& ctx, GLFWwindow* window);
    ~SwapChain();

    SwapChain(const SwapChain&) = delete;
    SwapChain& operator=(const SwapChain&) = delete;

    // Framebuffers need a render pass, and the render pass needs this
    // swapchain's formats - so framebuffers are made in a second step.
    void createFramebuffers(VkRenderPass renderPass);

    // Waits for the GPU, tears everything down, rebuilds at the window's new
    // size. Blocks while the window is minimized (0x0 area).
    void recreate(GLFWwindow* window, VkRenderPass renderPass);

    VkSwapchainKHR handle() const { return swapChain_; }
    VkFormat imageFormat() const { return imageFormat_; }
    VkFormat depthFormat() const { return depthFormat_; }
    VkExtent2D extent() const { return extent_; }
    size_t imageCount() const { return images_.size(); }
    VkFramebuffer framebuffer(uint32_t imageIndex) const { return framebuffers_[imageIndex]; }

private:
    void create(GLFWwindow* window);
    void createImageViews();
    void createDepthResources();
    void cleanup(); // safe on a half-built object; leaves everything empty

    const VulkanContext& ctx_;
    VkSwapchainKHR swapChain_ = VK_NULL_HANDLE;
    std::vector<VkImage> images_;           // owned by the swapchain itself
    VkFormat imageFormat_{};
    VkExtent2D extent_{};
    std::vector<VkImageView> imageViews_;
    std::vector<VkFramebuffer> framebuffers_;
    VkFormat depthFormat_{};
    VkImage depthImage_ = VK_NULL_HANDLE;
    VkDeviceMemory depthImageMemory_ = VK_NULL_HANDLE;
    VkImageView depthImageView_ = VK_NULL_HANDLE;
};
