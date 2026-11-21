// TextureArray.h - the block texture array: one 64x64 layer per tile listed in
// Blocks.cpp, with a full mip chain, sampled in the fragment shader as a
// sampler2DArray (so one draw call can show every block type, and tiles can
// never bleed into each other the way an atlas can).
#pragma once
#include "Common.h"
#include "VulkanContext.h"
#include <string>

class TextureArray {
public:
    // Loads every tile from `directory` (which must end with a path
    // separator). Throws with a clear message if a file is missing or is not
    // TILE_SIZE x TILE_SIZE.
    TextureArray(const VulkanContext& ctx, const std::string& directory);
    ~TextureArray();

    TextureArray(const TextureArray&) = delete;
    TextureArray& operator=(const TextureArray&) = delete;

    VkImageView view() const { return view_; }
    VkSampler sampler() const { return sampler_; }
    uint32_t layerCount() const { return layers_; }

private:
    void cleanup(); // safe on a half-built object

    const VulkanContext& ctx_;
    VkImage image_ = VK_NULL_HANDLE;
    VmaAllocation allocation_ = VK_NULL_HANDLE;
    VkImageView view_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    uint32_t layers_ = 0;
};
