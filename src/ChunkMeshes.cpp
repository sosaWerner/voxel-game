#include "ChunkMeshes.h"
#include "Pipeline.h" // ChunkPushConstants
#include <utility>

void ChunkMeshes::set(const ChunkCoord& coord, const std::vector<Vertex>& vertices,
                      const std::vector<uint32_t>& indices, uint64_t frame) {
    if (vertices.empty() || indices.empty()) {
        remove(coord, frame); // nothing to draw: make sure no stale mesh stays
        return;
    }

    // Build the new mesh FIRST: if the upload throws, the old one is untouched.
    MeshBuffers fresh(ctx_, vertices, indices);

    auto it = meshes_.find(coord);
    if (it == meshes_.end()) {
        meshes_.emplace(coord, std::move(fresh));
    } else {
        retired_.push_back({ std::move(it->second), frame });
        it->second = std::move(fresh);
    }
}

void ChunkMeshes::remove(const ChunkCoord& coord, uint64_t frame) {
    auto it = meshes_.find(coord);
    if (it == meshes_.end()) return;
    retired_.push_back({ std::move(it->second), frame });
    meshes_.erase(it);
}

void ChunkMeshes::collectRetired(uint64_t frame) {
    for (size_t i = 0; i < retired_.size();) {
        if (frame >= retired_[i].retiredAtFrame + MAX_FRAMES_IN_FLIGHT) {
            retired_[i] = std::move(retired_.back()); // order doesn't matter
            retired_.pop_back();                      // destroys the old buffers
        } else {
            ++i;
        }
    }
}

void ChunkMeshes::draw(VkCommandBuffer cmd, VkPipelineLayout layout) const {
    for (const auto& [coord, mesh] : meshes_) {
        const ChunkPushConstants push{ chunkOrigin(coord) };
        vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(push), &push);

        const VkBuffer vertexBuffers[] = { mesh.vertexBuffer() };
        const VkDeviceSize offsets[] = { 0 };
        vkCmdBindVertexBuffers(cmd, 0, 1, vertexBuffers, offsets);
        vkCmdBindIndexBuffer(cmd, mesh.indexBuffer(), 0, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(cmd, mesh.indexCount(), 1, 0, 0, 0);
    }
}
