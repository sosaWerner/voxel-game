// stb_image is a single-header library: exactly ONE .cpp file must define
// STB_IMAGE_IMPLEMENTATION before including it. This is that file.
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include "TextureArray.h"
#include "Blocks.h"
#include "Buffers.h"
#include <array>
#include <cmath>
#include <cstring>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <vector>

namespace {

constexpr VkFormat kFormat = VK_FORMAT_R8G8B8A8_SRGB;

using Pixels = std::vector<uint8_t>; // RGBA8, tightly packed

// Loads a PNG that must be exactly TILE_SIZE x TILE_SIZE.
Pixels loadTile(const std::string& path) {
    int w = 0, h = 0, channels = 0;
    std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> data(
        stbi_load(path.c_str(), &w, &h, &channels, STBI_rgb_alpha), &stbi_image_free);
    if (!data) throw std::runtime_error("Failed to load block texture: " + path);
    if (w != TILE_SIZE || h != TILE_SIZE) {
        throw std::runtime_error("Block texture " + path + " is " + std::to_string(w) + "x" +
                                 std::to_string(h) + ", expected " + std::to_string(TILE_SIZE) +
                                 "x" + std::to_string(TILE_SIZE));
    }
    return Pixels(data.get(), data.get() + static_cast<size_t>(w) * h * 4);
}

// Lays `fringe`'s pixels over the top rows of `base` with a ragged lower edge,
// like the grass lip on the side of a grass block. The depth of each column is
// a fixed function of x, so the result is deterministic, and the tile still
// repeats cleanly left/right because every column is independent.
//
// (Kenney's *_overlay tiles are full-tile FRAMES, not side fringes, so they
// can't be used for this.)
void applyTopFringe(Pixels& base, const Pixels& fringe) {
    for (int x = 0; x < TILE_SIZE; x++) {
        const unsigned h = static_cast<unsigned>(x) * 2654435761u;         // cheap integer hash
        const int depth = 9 + static_cast<int>((h >> 28) % 7);              // 9..15 rows of 64
        for (int y = 0; y < depth; y++) {
            const size_t i = (static_cast<size_t>(y) * TILE_SIZE + x) * 4;
            std::memcpy(&base[i], &fringe[i], 4);
        }
    }
}

// sRGB <-> linear, so averaging pixels for mipmaps doesn't darken the image.
float srgbToLinear(uint8_t v) {
    const float c = v / 255.0f;
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}
uint8_t linearToSrgb(float l) {
    const float c = l <= 0.0031308f ? l * 12.92f : 1.055f * std::pow(l, 1.0f / 2.4f) - 0.055f;
    return static_cast<uint8_t>(std::fmin(std::fmax(c, 0.0f), 1.0f) * 255.0f + 0.5f);
}

// 2x2 box filter in linear light. Alpha is averaged directly.
Pixels downsample(const Pixels& src, int size) {
    const int out = size / 2;
    Pixels dst(static_cast<size_t>(out) * out * 4);
    for (int y = 0; y < out; y++) {
        for (int x = 0; x < out; x++) {
            for (int c = 0; c < 4; c++) {
                float sum = 0.0f;
                for (int dy = 0; dy < 2; dy++) {
                    for (int dx = 0; dx < 2; dx++) {
                        const uint8_t v = src[(static_cast<size_t>(2 * y + dy) * size + (2 * x + dx)) * 4 + c];
                        sum += (c == 3) ? v / 255.0f : srgbToLinear(v);
                    }
                }
                sum *= 0.25f;
                dst[(static_cast<size_t>(y) * out + x) * 4 + c] =
                    (c == 3) ? static_cast<uint8_t>(sum * 255.0f + 0.5f) : linearToSrgb(sum);
            }
        }
    }
    return dst;
}

// Records an image layout transition for ALL mips and layers (does not submit).
void recordTransition(VkCommandBuffer cmd, VkImage image, uint32_t mips, uint32_t layers,
                      VkImageLayout oldLayout, VkImageLayout newLayout) {
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, layers };

    VkPipelineStageFlags src, dst;
    if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        src = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        dst = VK_PIPELINE_STAGE_TRANSFER_BIT;
    } else if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL &&
               newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        src = VK_PIPELINE_STAGE_TRANSFER_BIT;
        dst = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    } else {
        throw std::invalid_argument("Unsupported image layout transition!");
    }
    vkCmdPipelineBarrier(cmd, src, dst, 0, 0, nullptr, 0, nullptr, 1, &barrier);
}

} // namespace

TextureArray::TextureArray(const VulkanContext& ctx, const std::string& directory) : ctx_(ctx) {
    try {
        // --- 1. Build every tile's mip chain on the CPU ---
        const auto& tiles = tileSources();
        layers_ = static_cast<uint32_t>(tiles.size());

        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(ctx_.physicalDevice, &props);
        if (layers_ > props.limits.maxImageArrayLayers) {
            throw std::runtime_error("Too many block tiles for this GPU's texture array limit!");
        }

        uint32_t mips = 1;
        for (int s = TILE_SIZE; s > 1; s /= 2) mips++;

        // chain[tile][mip] = pixels
        std::vector<std::vector<Pixels>> chain(layers_);
        for (uint32_t t = 0; t < layers_; t++) {
            Pixels base = loadTile(directory + tiles[t].file);
            if (tiles[t].fringeFile) applyTopFringe(base, loadTile(directory + tiles[t].fringeFile));
            chain[t].push_back(std::move(base));
            for (uint32_t m = 1; m < mips; m++) {
                chain[t].push_back(downsample(chain[t][m - 1], TILE_SIZE >> (m - 1)));
            }
        }

        // --- 2. Pack into one staging buffer, mip-major: for each mip, all layers in order ---
        std::vector<VkBufferImageCopy> regions;
        VkDeviceSize totalBytes = 0;
        for (uint32_t m = 0; m < mips; m++) {
            const uint32_t size = TILE_SIZE >> m;
            VkBufferImageCopy r{};
            r.bufferOffset = totalBytes;
            r.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, m, 0, layers_ };
            r.imageExtent = { size, size, 1 };
            regions.push_back(r);
            totalBytes += static_cast<VkDeviceSize>(size) * size * 4 * layers_;
        }
        std::vector<uint8_t> blob(static_cast<size_t>(totalBytes));
        for (uint32_t m = 0; m < mips; m++) {
            const size_t layerBytes = chain[0][m].size();
            for (uint32_t t = 0; t < layers_; t++) {
                std::memcpy(blob.data() + regions[m].bufferOffset + layerBytes * t,
                            chain[t][m].data(), layerBytes);
            }
        }
        Buffer staging = createBuffer(ctx_, totalBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                      BufferMemory::HostMapped);
        staging.write(blob.data(), totalBytes);

        // --- 3. Create the GPU image ---
        VkImageCreateInfo imageInfo{};
        imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        imageInfo.imageType = VK_IMAGE_TYPE_2D;
        imageInfo.extent = { static_cast<uint32_t>(TILE_SIZE), static_cast<uint32_t>(TILE_SIZE), 1 };
        imageInfo.mipLevels = mips;
        imageInfo.arrayLayers = layers_;
        imageInfo.format = kFormat;
        imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
        imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        imageInfo.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
        imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        VmaAllocationCreateInfo allocInfo{};
        allocInfo.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        if (vmaCreateImage(ctx_.allocator, &imageInfo, &allocInfo, &image_, &allocation_, nullptr) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create block texture array!");
        }

        // --- 4. Transition -> copy every mip/layer -> transition, in ONE submit ---
        VkCommandBuffer cmd = beginSingleTimeCommands(ctx_);
        recordTransition(cmd, image_, mips, layers_, VK_IMAGE_LAYOUT_UNDEFINED,
                         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        vkCmdCopyBufferToImage(cmd, staging.handle(), image_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               static_cast<uint32_t>(regions.size()), regions.data());
        recordTransition(cmd, image_, mips, layers_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                         VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        endSingleTimeCommands(ctx_, cmd);

        // --- 5. View (2D array, all mips) ---
        VkImageViewCreateInfo viewInfo{};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = image_;
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
        viewInfo.format = kFormat;
        viewInfo.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, layers_ };
        if (vkCreateImageView(ctx_.device, &viewInfo, nullptr, &view_) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create block texture view!");
        }

        // --- 6. Sampler: crisp when magnified (pixel look up close), smooth
        // mip blending + anisotropy for the ground seen at shallow angles ---
        VkSamplerCreateInfo samplerInfo{};
        samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        samplerInfo.magFilter = VK_FILTER_NEAREST;
        samplerInfo.minFilter = VK_FILTER_LINEAR;
        samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerInfo.anisotropyEnable = ctx_.maxAnisotropy > 1.0f ? VK_TRUE : VK_FALSE;
        samplerInfo.maxAnisotropy = ctx_.maxAnisotropy;
        samplerInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
        samplerInfo.compareOp = VK_COMPARE_OP_ALWAYS;
        samplerInfo.minLod = 0.0f;
        samplerInfo.maxLod = static_cast<float>(mips);
        if (vkCreateSampler(ctx_.device, &samplerInfo, nullptr, &sampler_) != VK_SUCCESS) {
            throw std::runtime_error("Failed to create block texture sampler!");
        }
        std::cout << "Block textures loaded: " << layers_ << " layers, " << mips << " mip levels.\n";
    } catch (...) {
        cleanup();
        throw;
    }
}

TextureArray::~TextureArray() { cleanup(); }

void TextureArray::cleanup() {
    vkDestroySampler(ctx_.device, sampler_, nullptr);
    vkDestroyImageView(ctx_.device, view_, nullptr);
    if (image_ != VK_NULL_HANDLE) vmaDestroyImage(ctx_.allocator, image_, allocation_);
    sampler_ = VK_NULL_HANDLE;
    view_ = VK_NULL_HANDLE;
    image_ = VK_NULL_HANDLE;
    allocation_ = VK_NULL_HANDLE;
}
