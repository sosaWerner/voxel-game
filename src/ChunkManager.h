// ChunkManager.h - streams chunks around the player: decides which chunks
// should exist, generates and meshes them on worker threads, and hands finished
// meshes to the main thread for GPU upload.
//
// This class is CPU-only on purpose (no Vulkan): it returns MeshUpdates and
// removals, and main() gives them to the Renderer. That keeps all GPU calls on
// the main thread and lets the whole pipeline be tested headless under
// ASan/TSan.
//
// SAFETY MODEL (fixes the demo's use-after-free by construction):
//  * Only the main thread touches the chunk table. Workers never see Entry or
//    Chunk objects; a job gets its inputs BY VALUE (a coord, a ticket, a copy
//    of the block data) and returns an owned result through a mutex-protected
//    queue that is shared via shared_ptr.
//  * Every request carries a ticket (monotonic id). A result is applied only if
//    its ticket still matches the entry's current ticket; otherwise the chunk
//    was unloaded, reloaded or changed meanwhile and the result is dropped.
//  * The ThreadPool is the LAST member, so it is destroyed (and its workers
//    joined) before anything else.
#pragma once
#include "Chunk.h"
#include "ThreadPool.h"
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

// Produces a chunk's blocks. Called on worker threads: it must be thread-safe
// (a pure function of the coordinate / seed).
using ChunkGenerator = std::function<Chunk(const ChunkCoord&)>;

struct ChunkManagerConfig {
    int radius = 6;              // horizontal load radius, in chunks (circular)
    int yMin = 0, yMax = 1;      // vertical range of chunks, inclusive
    int unloadMargin = 1;        // keep chunks this much beyond `radius` (hysteresis)
    unsigned threads = 0;        // 0 = auto
    int maxInFlight = 0;         // 0 = 2 * threads
    int maxUploadsPerFrame = 8;  // meshes handed to the renderer per update()
};

struct ChunkManagerStats {
    size_t loaded = 0;           // entries in the table
    size_t meshed = 0;           // entries with a current mesh (possibly empty)
    size_t inFlight = 0;         // jobs running or queued
    size_t pendingUploads = 0;   // finished meshes not yet handed out
    uint64_t generated = 0;      // total generation results applied
    uint64_t meshesBuilt = 0;    // total mesh results applied
    uint64_t staleDropped = 0;   // results discarded because their ticket was stale
    uint64_t failed = 0;         // jobs that threw
};

class ChunkManager {
public:
    struct Output {
        std::vector<MeshUpdate> uploads;    // upload these (empty mesh = clear that chunk's GPU mesh)
        std::vector<ChunkCoord> removed;    // chunks unloaded: drop their GPU meshes
    };

    ChunkManager(ChunkGenerator generator, const ChunkManagerConfig& config = {});
    ~ChunkManager();

    ChunkManager(const ChunkManager&) = delete;
    ChunkManager& operator=(const ChunkManager&) = delete;

    // Call once per frame on the main thread. `outputs` are appended to.
    void update(const glm::vec3& playerPos, Output& out);

    // True when nothing is generating, meshing or waiting to be uploaded.
    bool idle() const;
    ChunkManagerStats stats() const;
    unsigned threadCount() const { return pool_->threadCount(); }

    // Blocks in the world: lookup of a loaded chunk (main thread only).
    const Chunk* chunkAt(const ChunkCoord& c) const;

private:
    enum class State { Requested, Generated, Meshing, Meshed };

    struct Entry {
        State state = State::Requested;
        std::shared_ptr<const Chunk> data;
        uint64_t ticket = 0;          // id of the request currently allowed to answer
        bool hasGpuMesh = false;      // the renderer holds a non-empty mesh for it
        std::optional<MeshUpdate> pendingUpload;
    };

    struct GenResult  { ChunkCoord coord; uint64_t ticket; bool ok; Chunk chunk; };
    struct MeshResult { ChunkCoord coord; uint64_t ticket; bool ok; MeshUpdate mesh; };
    struct Results {
        std::mutex mutex;
        std::vector<GenResult> gen;
        std::vector<MeshResult> mesh;
    };

    void drainResults();
    void dispatchJobs(const ChunkCoord& center);
    void invalidateNeighbours(const ChunkCoord& c);
    bool neighboursReady(const ChunkCoord& c) const;
    static long distSq(const ChunkCoord& a, const ChunkCoord& b);

    ChunkGenerator generator_;
    ChunkManagerConfig config_;
    std::map<ChunkCoord, Entry> entries_;
    std::shared_ptr<Results> results_ = std::make_shared<Results>();
    uint64_t nextTicket_ = 1;
    size_t inFlight_ = 0;
    ChunkManagerStats counters_;
    int maxInFlight_ = 2;

    std::unique_ptr<ThreadPool> pool_; // MUST stay last: destroyed first, joins workers
};
