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

void ChunkMeshes::setBatch(std::vector<MeshUpdate>& updates, uint64_t frame) {
    // Plan the staging layout: for each non-empty mesh, vertices then indices.
    struct Planned { size_t update; VkDeviceSize vOff, iOff, vBytes, iBytes; };
    std::vector<Planned> planned;
    VkDeviceSize total = 0;
    for (size_t i = 0; i < updates.size(); i++) {
        const MeshUpdate& u = updates[i];
        if (u.vertices.empty() || u.indices.empty()) continue;
        Planned p{ i, total, 0, sizeof(Vertex) * u.vertices.size(), sizeof(uint32_t) * u.indices.size() };
        p.iOff = p.vOff + p.vBytes;
        total = p.iOff + p.iBytes;
        planned.push_back(p);
    }

    std::vector<MeshBuffers> fresh; // parallel to `planned`
    if (!planned.empty()) {
        Buffer staging = createBuffer(ctx_, total, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, BufferMemory::HostMapped);
        VkCommandBuffer cmd = beginSingleTimeCommands(ctx_);
        try {
            fresh.reserve(planned.size());
            for (const Planned& p : planned) {
                const MeshUpdate& u = updates[p.update];
                staging.write(u.vertices.data(), p.vBytes, p.vOff);
                staging.write(u.indices.data(), p.iBytes, p.iOff);
                Buffer v = createBuffer(ctx_, p.vBytes,
                    VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::DeviceLocal);
                Buffer ix = createBuffer(ctx_, p.iBytes,
                    VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::DeviceLocal);
                VkBufferCopy vr{ p.vOff, 0, p.vBytes };
                VkBufferCopy ir{ p.iOff, 0, p.iBytes };
                vkCmdCopyBuffer(cmd, staging.handle(), v.handle(), 1, &vr);
                vkCmdCopyBuffer(cmd, staging.handle(), ix.handle(), 1, &ir);
                fresh.emplace_back(std::move(v), std::move(ix), static_cast<uint32_t>(u.indices.size()));
            }
        } catch (...) {
            vkEndCommandBuffer(cmd);
            vkFreeCommandBuffers(ctx_.device, ctx_.commandPool, 1, &cmd);
            throw; // nothing was committed; `fresh` frees itself
        }
        endSingleTimeCommands(ctx_, cmd); // one submit + wait for the whole batch
    }

    // Commit: nothing below can throw GPU errors.
    size_t next = 0;
    for (size_t i = 0; i < updates.size(); i++) {
        if (next < planned.size() && planned[next].update == i) {
            auto it = meshes_.find(updates[i].coord);
            if (it == meshes_.end()) {
                meshes_.emplace(updates[i].coord, std::move(fresh[next]));
            } else {
                retired_.push_back({ std::move(it->second), frame });
                it->second = std::move(fresh[next]);
            }
            next++;
        } else {
            remove(updates[i].coord, frame);
        }
    }
}

uint32_t ChunkMeshes::draw(VkCommandBuffer cmd, VkPipelineLayout layout, const Frustum& frustum) const {
    uint32_t drawn = 0;
    const float size = static_cast<float>(CHUNK_SIZE);
    for (const auto& [coord, mesh] : meshes_) {
        const glm::vec3 origin = chunkOrigin(coord);
        if (!frustum.intersectsAabb(origin, origin + glm::vec3(size))) continue;

        const ChunkPushConstants push{ origin };
        vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(push), &push);

        const VkBuffer vertexBuffers[] = { mesh.vertexBuffer() };
        const VkDeviceSize offsets[] = { 0 };
        vkCmdBindVertexBuffers(cmd, 0, 1, vertexBuffers, offsets);
        vkCmdBindIndexBuffer(cmd, mesh.indexBuffer(), 0, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(cmd, mesh.indexCount(), 1, 0, 0, 0);
        drawn++;
    }
    return drawn;
}
