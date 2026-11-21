// VulkanContext.h - the "foundation" objects that live for the whole run:
// instance, surface, GPU choice, logical device, queues, command pool.
// Everything else (swapchain, pipeline, buffers...) is built ON TOP of this.
#pragma once
#include "Common.h"
#include "vk_mem_alloc.h" // declarations only; the implementation lives in VmaImpl.cpp
#include <vector>

struct QueueFamilyIndices {
    int graphicsFamily = -1;
    int presentFamily  = -1;
    bool isComplete() const { return graphicsFamily >= 0 && presentFamily >= 0; }
};

struct SwapChainSupportDetails {
    VkSurfaceCapabilitiesKHR capabilities{};
    std::vector<VkSurfaceFormatKHR> formats;
    std::vector<VkPresentModeKHR> presentModes;
};

// Used by both GPU selection (VulkanContext.cpp) and swapchain creation
// (SwapChain.cpp), so it is declared here.
SwapChainSupportDetails querySwapChainSupport(VkPhysicalDevice device, VkSurfaceKHR surface);

class VulkanContext {
public:
    // Creates everything, or throws (and cleans up whatever it had made so far).
    explicit VulkanContext(GLFWwindow* window);
    ~VulkanContext();

    // Owns raw Vulkan handles, so copying would mean double-destroying them.
    VulkanContext(const VulkanContext&) = delete;
    VulkanContext& operator=(const VulkanContext&) = delete;

    VkInstance       instance       = VK_NULL_HANDLE;
    VkSurfaceKHR     surface        = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkDevice         device         = VK_NULL_HANDLE;
    VkQueue          graphicsQueue  = VK_NULL_HANDLE;
    VkQueue          presentQueue   = VK_NULL_HANDLE;
    VkCommandPool    commandPool    = VK_NULL_HANDLE;
    // GPU memory allocator. Created right after the device, destroyed right
    // before it, so every Buffer/Texture/depth image must die before ctx.
    VmaAllocator     allocator      = VK_NULL_HANDLE;
    // Anisotropic filtering strength actually enabled on the device
    // (1.0 = unsupported/off). Samplers use this instead of assuming support.
    float            maxAnisotropy  = 1.0f;
    QueueFamilyIndices queueFamilies;

private:
    void createInstance();
    void createSurface(GLFWwindow* window);
    void pickPhysicalDevice();
    void createLogicalDevice();
    void createAllocator();
    void createCommandPool();
    void cleanup(); // safe to call on a half-built object
};
