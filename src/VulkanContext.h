// VulkanContext.h - the "foundation" objects that live for the whole run:
// instance, surface, GPU choice, logical device, queues, command pool.
// Everything else (swapchain, pipeline, buffers...) is built ON TOP of this.
#pragma once
#include "Common.h"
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
    QueueFamilyIndices queueFamilies;

    // Finds a GPU memory type matching both the resource's requirements
    // (typeFilter) and the properties we want (host-visible, device-local...).
    uint32_t findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties) const;

private:
    void createInstance();
    void createSurface(GLFWwindow* window);
    void pickPhysicalDevice();
    void createLogicalDevice();
    void createCommandPool();
    void cleanup(); // safe to call on a half-built object
};
