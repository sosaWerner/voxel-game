// ChunkMeshes.h - the GPU meshes of all loaded chunks, one per chunk.
//
// FRAME-IN-FLIGHT SAFETY: when a chunk's mesh is replaced or removed, the GPU
// may still be executing a recent frame that reads the OLD buffers. So the old
// mesh is not destroyed immediately; it is parked in a "retired" list and only
// freed once enough frames have passed that no in-flight frame can use it.
//
// "frame" below is the Renderer's monotonically increasing count of submitted
// frames. A mesh retired at frame N may be used by frames up to N-1, and
// frame N-1 is guaranteed finished once the Renderer reaches frame
// N + MAX_FRAMES_IN_FLIGHT (it has then waited on that frame's fence).
//
// Empty meshes (all-air or fully hidden chunks) never get GPU buffers.
//
// Not thread-safe: Phase 2c's ChunkManager uploads from the main thread only.
#pragma once
#include "Buffers.h"
#include "Chunk.h"
#include "Frustum.h"
#include "VulkanContext.h"
#include <map>
#include <vector>

class ChunkMeshes {
public:
    explicit ChunkMeshes(const VulkanContext& ctx) : ctx_(ctx) {}

    // Uploads a mesh for `coord`, replacing (and retiring) any previous one.
    // If the mesh is empty, the chunk simply ends up with no GPU mesh.
    void set(const ChunkCoord& coord, const std::vector<Vertex>& vertices,
             const std::vector<uint32_t>& indices, uint64_t frame);

    // Uploads many meshes with ONE staging buffer and ONE queue submit/wait
    // (instead of one stall per buffer). Empty updates remove the chunk's mesh.
    // All-or-nothing: if any GPU allocation throws, no chunk is changed.
    void setBatch(std::vector<MeshUpdate>& updates, uint64_t frame);

    // Drops the chunk's mesh (retired, not destroyed immediately).
    void remove(const ChunkCoord& coord, uint64_t frame);

    // Frees retired meshes that no in-flight frame can still reference.
    void collectRetired(uint64_t frame);

    // Records one indexed draw per non-empty chunk (pipeline + descriptor
    // sets must already be bound). Pushes each chunk's origin. Chunks entirely
    // outside `frustum` are skipped. Returns how many were drawn.
    uint32_t draw(VkCommandBuffer cmd, VkPipelineLayout layout, const Frustum& frustum) const;

    size_t meshCount() const { return meshes_.size(); }
    size_t retiredCount() const { return retired_.size(); }

private:
    struct Retired {
        MeshBuffers mesh;
        uint64_t retiredAtFrame;
    };

    const VulkanContext& ctx_;
    std::map<ChunkCoord, MeshBuffers> meshes_;
    std::vector<Retired> retired_;
};
