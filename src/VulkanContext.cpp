#include "VulkanContext.h"

#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace {

// Validation is ON unless CMake is told otherwise (-DVOXEL_VALIDATION=OFF).
#ifdef ENABLE_VALIDATION
constexpr bool kEnableValidation = true;
#else
constexpr bool kEnableValidation = false;
#endif

const std::vector<const char*> kValidationLayers = { "VK_LAYER_KHRONOS_validation" };
const std::vector<const char*> kDeviceExtensions = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };

bool checkValidationLayerSupport() {
    uint32_t layerCount;
    vkEnumerateInstanceLayerProperties(&layerCount, nullptr);
    std::vector<VkLayerProperties> available(layerCount);
    vkEnumerateInstanceLayerProperties(&layerCount, available.data());

    for (const char* name : kValidationLayers) {
        bool found = false;
        for (const auto& props : available) {
            if (std::strcmp(name, props.layerName) == 0) { found = true; break; }
        }
        if (!found) return false;
    }
    return true;
}

bool checkDeviceExtensionSupport(VkPhysicalDevice device) {
    uint32_t count;
    vkEnumerateDeviceExtensionProperties(device, nullptr, &count, nullptr);
    std::vector<VkExtensionProperties> available(count);
    vkEnumerateDeviceExtensionProperties(device, nullptr, &count, available.data());

    for (const char* required : kDeviceExtensions) {
        bool found = false;
        for (const auto& ext : available) {
            if (std::strcmp(required, ext.extensionName) == 0) { found = true; break; }
        }
        if (!found) return false;
    }
    return true;
}

// Prefers ONE family that can do both graphics and present (lets the
// swapchain use cheap EXCLUSIVE sharing); falls back to two separate ones.
QueueFamilyIndices findQueueFamilies(VkPhysicalDevice device, VkSurfaceKHR surface) {
    QueueFamilyIndices indices;

    uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(device, &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(device, &count, families.data());

    for (int i = 0; i < static_cast<int>(families.size()); i++) {
        const bool graphics = (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0;
        VkBool32 present = VK_FALSE;
        vkGetPhysicalDeviceSurfaceSupportKHR(device, i, surface, &present);

        if (graphics && indices.graphicsFamily < 0) indices.graphicsFamily = i;
        if (present  && indices.presentFamily  < 0) indices.presentFamily  = i;

        if (graphics && present) { // best case: one family does both
            indices.graphicsFamily = i;
            indices.presentFamily  = i;
            break;
        }
    }
    return indices;
}

bool isDeviceSuitable(VkPhysicalDevice device, VkSurfaceKHR surface) {
    if (!findQueueFamilies(device, surface).isComplete()) return false;
    if (!checkDeviceExtensionSupport(device)) return false;

    SwapChainSupportDetails support = querySwapChainSupport(device, surface);
    return !support.formats.empty() && !support.presentModes.empty();
}

} // namespace

SwapChainSupportDetails querySwapChainSupport(VkPhysicalDevice device, VkSurfaceKHR surface) {
    SwapChainSupportDetails details;
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device, surface, &details.capabilities);

    uint32_t formatCount;
    vkGetPhysicalDeviceSurfaceFormatsKHR(device, surface, &formatCount, nullptr);
    if (formatCount != 0) {
        details.formats.resize(formatCount);
        vkGetPhysicalDeviceSurfaceFormatsKHR(device, surface, &formatCount, details.formats.data());
    }

    uint32_t modeCount;
    vkGetPhysicalDeviceSurfacePresentModesKHR(device, surface, &modeCount, nullptr);
    if (modeCount != 0) {
        details.presentModes.resize(modeCount);
        vkGetPhysicalDeviceSurfacePresentModesKHR(device, surface, &modeCount, details.presentModes.data());
    }
    return details;
}

VulkanContext::VulkanContext(GLFWwindow* window) {
    try {
        createInstance();
        createSurface(window);
        pickPhysicalDevice();
        createLogicalDevice();
        createAllocator();
        createCommandPool();
    } catch (...) {
        cleanup(); // a constructor that throws never runs its destructor
        throw;
    }
}

VulkanContext::~VulkanContext() { cleanup(); }

void VulkanContext::cleanup() {
    // Reverse order of creation. Destroying VK_NULL_HANDLE is legal, so this
    // works no matter how far construction got.
    if (device != VK_NULL_HANDLE) {
        vkDestroyCommandPool(device, commandPool, nullptr);
        // The allocator must go before the device it allocates from.
        if (allocator != VK_NULL_HANDLE) vmaDestroyAllocator(allocator);
        vkDestroyDevice(device, nullptr);
    }
    if (instance != VK_NULL_HANDLE) {
        if (surface != VK_NULL_HANDLE) vkDestroySurfaceKHR(instance, surface, nullptr);
        vkDestroyInstance(instance, nullptr);
    }
    commandPool = VK_NULL_HANDLE;
    allocator = VK_NULL_HANDLE;
    device = VK_NULL_HANDLE;
    surface = VK_NULL_HANDLE;
    instance = VK_NULL_HANDLE;
}

void VulkanContext::createInstance() {
    if (kEnableValidation && !checkValidationLayerSupport()) {
        throw std::runtime_error("Validation layers requested, but not available! "
                                 "Did the vulkan-validation-layers package install correctly?");
    }

    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "Voxel Game";
    appInfo.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
    appInfo.pEngineName = "No Engine";
    appInfo.engineVersion = VK_MAKE_VERSION(0, 1, 0);
    appInfo.apiVersion = VK_API_VERSION_1_0;

    uint32_t glfwExtensionCount = 0;
    const char** glfwExtensions = glfwGetRequiredInstanceExtensions(&glfwExtensionCount);

    VkInstanceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &appInfo;
    createInfo.enabledExtensionCount = glfwExtensionCount;
    createInfo.ppEnabledExtensionNames = glfwExtensions;
    if (kEnableValidation) {
        createInfo.enabledLayerCount = static_cast<uint32_t>(kValidationLayers.size());
        createInfo.ppEnabledLayerNames = kValidationLayers.data();
    }

    if (vkCreateInstance(&createInfo, nullptr, &instance) != VK_SUCCESS) {
        throw std::runtime_error("Failed to create Vulkan instance!");
    }
    std::cout << "Vulkan instance created"
              << (kEnableValidation ? " (validation layers ON).\n" : " (validation layers OFF).\n");
}

void VulkanContext::createSurface(GLFWwindow* window) {
    if (glfwCreateWindowSurface(instance, window, nullptr, &surface) != VK_SUCCESS) {
        throw std::runtime_error("Failed to create window surface!");
    }
}

void VulkanContext::pickPhysicalDevice() {
    uint32_t deviceCount = 0;
    vkEnumeratePhysicalDevices(instance, &deviceCount, nullptr);
    if (deviceCount == 0) {
        throw std::runtime_error("Failed to find a GPU with Vulkan support!");
    }
    std::vector<VkPhysicalDevice> devices(deviceCount);
    vkEnumeratePhysicalDevices(instance, &deviceCount, devices.data());

    // Take the first suitable GPU, but prefer a discrete one if there is one
    // (on laptops that usually means "use the real GPU, not the integrated").
    VkPhysicalDevice chosen = VK_NULL_HANDLE;
    bool chosenIsDiscrete = false;

    std::cout << "Enumerating GPUs:\n";
    for (VkPhysicalDevice device : devices) {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(device, &props);
        std::cout << "  Found GPU: " << props.deviceName;

        if (isDeviceSuitable(device, surface)) {
            const bool discrete = props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
            if (chosen == VK_NULL_HANDLE || (discrete && !chosenIsDiscrete)) {
                chosen = device;
                chosenIsDiscrete = discrete;
            }
        } else {
            std::cout << "  (not suitable)";
        }
        std::cout << "\n";
    }

    if (chosen == VK_NULL_HANDLE) {
        throw std::runtime_error("Failed to find a suitable GPU!");
    }
    physicalDevice = chosen;
    queueFamilies = findQueueFamilies(physicalDevice, surface);

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(physicalDevice, &props);
    std::cout << "Using GPU: " << props.deviceName << "\n";
}

void VulkanContext::createLogicalDevice() {
    std::vector<uint32_t> uniqueFamilies = { static_cast<uint32_t>(queueFamilies.graphicsFamily) };
    if (queueFamilies.presentFamily != queueFamilies.graphicsFamily) {
        uniqueFamilies.push_back(static_cast<uint32_t>(queueFamilies.presentFamily));
    }

    float queuePriority = 1.0f;
    std::vector<VkDeviceQueueCreateInfo> queueInfos;
    for (uint32_t family : uniqueFamilies) {
        VkDeviceQueueCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        info.queueFamilyIndex = family;
        info.queueCount = 1;
        info.pQueuePriorities = &queuePriority;
        queueInfos.push_back(info);
    }

    // Ask for anisotropic filtering only if the GPU has it.
    VkPhysicalDeviceFeatures supported{};
    vkGetPhysicalDeviceFeatures(physicalDevice, &supported);
    VkPhysicalDeviceFeatures features{};
    if (supported.samplerAnisotropy) {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(physicalDevice, &props);
        features.samplerAnisotropy = VK_TRUE;
        maxAnisotropy = std::fmin(8.0f, props.limits.maxSamplerAnisotropy);
    }

    VkDeviceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    createInfo.queueCreateInfoCount = static_cast<uint32_t>(queueInfos.size());
    createInfo.pQueueCreateInfos = queueInfos.data();
    createInfo.pEnabledFeatures = &features;
    createInfo.enabledExtensionCount = static_cast<uint32_t>(kDeviceExtensions.size());
    createInfo.ppEnabledExtensionNames = kDeviceExtensions.data();

    if (vkCreateDevice(physicalDevice, &createInfo, nullptr, &device) != VK_SUCCESS) {
        throw std::runtime_error("Failed to create logical device!");
    }

    vkGetDeviceQueue(device, queueFamilies.graphicsFamily, 0, &graphicsQueue);
    vkGetDeviceQueue(device, queueFamilies.presentFamily, 0, &presentQueue);
}

void VulkanContext::createAllocator() {
    VmaAllocatorCreateInfo info{};
    info.vulkanApiVersion = VK_API_VERSION_1_0; // matches appInfo.apiVersion
    info.instance = instance;
    info.physicalDevice = physicalDevice;
    info.device = device;

    if (vmaCreateAllocator(&info, &allocator) != VK_SUCCESS) {
        throw std::runtime_error("Failed to create VMA allocator!");
    }
}

void VulkanContext::createCommandPool() {
    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = static_cast<uint32_t>(queueFamilies.graphicsFamily);

    if (vkCreateCommandPool(device, &poolInfo, nullptr, &commandPool) != VK_SUCCESS) {
        throw std::runtime_error("Failed to create command pool!");
    }
}
