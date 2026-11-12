// Texture.h - loads an image file and makes it usable by the fragment
// shader: VkImage (pixels in GPU memory) + VkImageView + VkSampler.
#pragma once
#include "Common.h"
#include "VulkanContext.h"
#include <string>

class Texture {
public:
    Texture(const VulkanContext& ctx, const std::string& path);
    ~Texture();

    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    VkImageView view() const { return view_; }
    VkSampler sampler() const { return sampler_; }

private:
    void cleanup(); // safe on a half-built object

    const VulkanContext& ctx_;
    VkImage image_ = VK_NULL_HANDLE;
    VmaAllocation allocation_ = VK_NULL_HANDLE;
    VkImageView view_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
};
