#include "ChunkManager.h"
#include <algorithm>
#include <cmath>
#include <iostream>

namespace {
int floorDiv(int v, int d) { return static_cast<int>(std::floor(static_cast<double>(v) / d)); }
}

ChunkManager::ChunkManager(ChunkGenerator generator, const ChunkManagerConfig& config)
    : generator_(std::move(generator)), config_(config),
      pool_(std::make_unique<ThreadPool>(config.threads)) {
    maxInFlight_ = config_.maxInFlight > 0 ? config_.maxInFlight
                                           : static_cast<int>(2 * pool_->threadCount());
}

ChunkManager::~ChunkManager() {
    pool_.reset(); // join workers first; jobs only hold values + the shared results queue
}

long ChunkManager::distSq(const ChunkCoord& a, const ChunkCoord& b) {
    const long dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return dx * dx + dy * dy + dz * dz;
}

const Chunk* ChunkManager::chunkAt(const ChunkCoord& c) const {
    auto it = entries_.find(c);
    return (it == entries_.end() || !it->second.data) ? nullptr : it->second.data.get();
}

bool ChunkManager::neighboursReady(const ChunkCoord& c) const {
    for (int dz = -1; dz <= 1; dz++)
        for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++) {
                if (!dx && !dy && !dz) continue;
                auto it = entries_.find({ c.x + dx, c.y + dy, c.z + dz });
                // A neighbour that is not loaded counts as air. One that IS
                // loaded must have its blocks first, or we would mesh against a hole.
                if (it != entries_.end() && it->second.state == State::Requested) return false;
            }
    return true;
}

// A chunk's blocks just appeared: neighbours that were already meshed (or are
// being meshed) used the old "air" assumption for this chunk, so they need a
// new mesh. Cancel any in-flight result by changing the ticket.
void ChunkManager::invalidateNeighbours(const ChunkCoord& c) {
    for (int dz = -1; dz <= 1; dz++)
        for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++) {
                if (!dx && !dy && !dz) continue;
                auto it = entries_.find({ c.x + dx, c.y + dy, c.z + dz });
                if (it == entries_.end()) continue;
                Entry& n = it->second;
                if (n.state == State::Meshed || n.state == State::Meshing) {
                    n.state = State::Generated;  // needs a (new) mesh
                    n.ticket = nextTicket_++;    // any in-flight answer is now stale
                    n.pendingUpload.reset();     // keep the old GPU mesh until the new one is ready
                }
            }
}

void ChunkManager::drainResults() {
    std::vector<GenResult> gen;
    std::vector<MeshResult> mesh;
    {
        std::lock_guard<std::mutex> lock(results_->mutex);
        gen.swap(results_->gen);
        mesh.swap(results_->mesh);
    }
    inFlight_ -= gen.size() + mesh.size();

    for (GenResult& r : gen) {
        auto it = entries_.find(r.coord);
        if (it == entries_.end() || it->second.ticket != r.ticket || it->second.state != State::Requested) {
            counters_.staleDropped++;
            continue;
        }
        if (!r.ok) { counters_.failed++; entries_.erase(it); continue; } // retried by the next update()
        Entry& e = it->second;
        e.data = std::make_shared<const Chunk>(std::move(r.chunk));
        e.state = State::Generated;
        counters_.generated++;
        invalidateNeighbours(r.coord);
    }

    for (MeshResult& r : mesh) {
        auto it = entries_.find(r.coord);
        if (it == entries_.end() || it->second.ticket != r.ticket || it->second.state != State::Meshing) {
            counters_.staleDropped++;
            continue;
        }
        Entry& e = it->second;
        if (!r.ok) { counters_.failed++; e.state = State::Generated; e.ticket = nextTicket_++; continue; }
        e.state = State::Meshed;
        counters_.meshesBuilt++;
        const bool empty = r.mesh.vertices.empty();
        if (!empty || e.hasGpuMesh) e.pendingUpload = std::move(r.mesh); // empty + had mesh => clears it
    }
}

void ChunkManager::dispatchJobs(const ChunkCoord& center) {
    struct Candidate { long dist; ChunkCoord coord; bool mesh; };
    std::vector<Candidate> cands;
    for (auto& [coord, e] : entries_) {
        if (e.state == State::Generated) {
            if (e.data->isEmpty()) {
                // Nothing to draw. Skip the job; just clear any mesh it had.
                e.state = State::Meshed;
                if (e.hasGpuMesh) { MeshUpdate u; u.coord = coord; e.pendingUpload = std::move(u); }
            } else if (neighboursReady(coord)) {
                cands.push_back({ distSq(coord, center), coord, true });
            }
        }
    }
    for (auto& [coord, e] : entries_) {
        if (e.state == State::Requested && e.ticket == 0) cands.push_back({ distSq(coord, center), coord, false });
    }
    std::sort(cands.begin(), cands.end(), [](const Candidate& a, const Candidate& b) {
        return a.dist != b.dist ? a.dist < b.dist : a.coord < b.coord;
    });

    for (const Candidate& c : cands) {
        if (static_cast<int>(inFlight_) >= maxInFlight_) break;
        Entry& e = entries_.at(c.coord);
        e.ticket = nextTicket_++;
        const uint64_t ticket = e.ticket;
        const ChunkCoord coord = c.coord;
        std::shared_ptr<Results> results = results_;

        if (!c.mesh) {
            ChunkGenerator gen = generator_; // copied: the job owns its own generator
            pool_->submit([results, gen, coord, ticket] {
                GenResult r{ coord, ticket, true, Chunk{} };
                try { r.chunk = gen(coord); } catch (const std::exception& ex) {
                    std::cerr << "Chunk generation failed: " << ex.what() << "\n";
                    r.ok = false;
                } catch (...) { r.ok = false; }
                std::lock_guard<std::mutex> lock(results->mutex);
                results->gen.push_back(std::move(r));
            });
        } else {
            // Snapshot the 3x3x3 neighbourhood into a padded value on THIS thread.
            auto padded = std::make_unique<PaddedBlocks>();
            const Chunk* hood[27] = {};
            for (int dz = -1; dz <= 1; dz++)
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++) {
                        auto it = entries_.find({ coord.x + dx, coord.y + dy, coord.z + dz });
                        if (it != entries_.end() && it->second.data) hood[neighbourIndex(dx, dy, dz)] = it->second.data.get();
                    }
            fillPadded(*padded, hood);
            e.state = State::Meshing;
            pool_->submit([results, padded = std::shared_ptr<PaddedBlocks>(std::move(padded)), coord, ticket] {
                MeshResult r{ coord, ticket, true, MeshUpdate{} };
                try {
                    r.mesh.coord = coord;
                    generateChunkMesh(*padded, r.mesh.vertices, r.mesh.indices);
                } catch (...) { r.ok = false; }
                std::lock_guard<std::mutex> lock(results->mutex);
                results->mesh.push_back(std::move(r));
            });
        }
        inFlight_++;
    }
}

void ChunkManager::update(const glm::vec3& playerPos, Output& out) {
    const int cs = CHUNK_SIZE;
    const ChunkCoord center{ floorDiv(static_cast<int>(std::floor(playerPos.x)), cs), 0,
                             floorDiv(static_cast<int>(std::floor(playerPos.z)), cs) };
    const int r = config_.radius;
    const long keep = static_cast<long>(r + config_.unloadMargin) * (r + config_.unloadMargin);

    // 1. Apply finished work.
    drainResults();

    // 2. Unload chunks that are well outside the radius.
    for (auto it = entries_.begin(); it != entries_.end();) {
        const long dx = it->first.x - center.x, dz = it->first.z - center.z;
        if (dx * dx + dz * dz > keep) {
            if (it->second.hasGpuMesh) out.removed.push_back(it->first);
            it = entries_.erase(it); // in-flight results for it will be dropped (no entry / new ticket)
        } else {
            ++it;
        }
    }

    // 3. Request chunks that should exist. New entries have ticket 0 = "not dispatched yet".
    for (int dz = -r; dz <= r; dz++)
        for (int dx = -r; dx <= r; dx++) {
            if (dx * dx + dz * dz > r * r) continue;
            for (int y = config_.yMin; y <= config_.yMax; y++) {
                const ChunkCoord c{ center.x + dx, y, center.z + dz };
                if (entries_.find(c) == entries_.end()) entries_.emplace(c, Entry{});
            }
        }

    // 4. Start new jobs, nearest chunks first.
    dispatchJobs(center);

    // 5. Hand finished meshes to the renderer, nearest first, within the budget.
    std::vector<std::pair<long, ChunkCoord>> ready;
    for (auto& [coord, e] : entries_) if (e.pendingUpload) ready.push_back({ distSq(coord, center), coord });
    std::sort(ready.begin(), ready.end());
    int budget = config_.maxUploadsPerFrame;
    for (auto& [d, coord] : ready) {
        if (budget-- <= 0) break;
        Entry& e = entries_.at(coord);
        e.hasGpuMesh = !e.pendingUpload->vertices.empty();
        out.uploads.push_back(std::move(*e.pendingUpload));
        e.pendingUpload.reset();
    }
}

bool ChunkManager::idle() const {
    if (inFlight_ != 0) return false;
    for (const auto& [coord, e] : entries_) {
        if (e.state != State::Meshed || e.pendingUpload) return false;
    }
    return true;
}

ChunkManagerStats ChunkManager::stats() const {
    ChunkManagerStats s = counters_;
    s.loaded = entries_.size();
    s.inFlight = inFlight_;
    for (const auto& [coord, e] : entries_) {
        if (e.state == State::Meshed) s.meshed++;
        if (e.pendingUpload) s.pendingUploads++;
    }
    return s;
}
