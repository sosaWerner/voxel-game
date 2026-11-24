// Frustum.h - view-frustum culling. Extracts the six clip planes from a
// view-projection matrix (Gribb/Hartmann) and tests axis-aligned boxes.
// Works for Vulkan's [0,1] depth range (GLM_FORCE_DEPTH_ZERO_TO_ONE); the
// projection's Y flip only swaps the top/bottom planes, which is harmless.
#pragma once
#include "Common.h"
#include <array>

class Frustum {
public:
    Frustum() = default;
    explicit Frustum(const glm::mat4& viewProj) {
        // Row i of the matrix (GLM is column-major: m[col][row]).
        auto row = [&](int i) { return glm::vec4(viewProj[0][i], viewProj[1][i], viewProj[2][i], viewProj[3][i]); };
        const glm::vec4 r0 = row(0), r1 = row(1), r2 = row(2), r3 = row(3);
        planes_[0] = r3 + r0; // left
        planes_[1] = r3 - r0; // right
        planes_[2] = r3 + r1; // bottom
        planes_[3] = r3 - r1; // top
        planes_[4] = r2;      // near  (depth >= 0)
        planes_[5] = r3 - r2; // far   (depth <= w)
        for (auto& p : planes_) p /= glm::length(glm::vec3(p));
    }

    // False only if the box is entirely outside one plane (conservative: it may
    // report true for a box just outside a frustum corner, never the reverse).
    bool intersectsAabb(const glm::vec3& mn, const glm::vec3& mx) const {
        for (const glm::vec4& p : planes_) {
            const glm::vec3 positive(p.x >= 0 ? mx.x : mn.x, p.y >= 0 ? mx.y : mn.y, p.z >= 0 ? mx.z : mn.z);
            if (glm::dot(glm::vec3(p), positive) + p.w < 0.0f) return false;
        }
        return true;
    }

private:
    std::array<glm::vec4, 6> planes_{};
};
