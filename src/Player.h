// Player.h - walking physics: gravity, jumping and collision with solid blocks.
// CPU-only (no GLFW, no Vulkan) so it can be tested headless. The world is
// reached through a callback that answers "is the block at x,y,z solid?".
#pragma once
#include "Common.h"
#include <functional>

using SolidQuery = std::function<bool(int x, int y, int z)>;

struct Player {
    static constexpr float HALF_WIDTH = 0.3f;  // body is 0.6 x 1.8 x 0.6 blocks
    static constexpr float HEIGHT_BLOCKS = 1.8f;
    static constexpr float EYE_HEIGHT = 1.62f;

    glm::vec3 feet{0.0f};       // bottom centre of the body
    float velocityY = 0.0f;
    bool onGround = false;
    float accumulator = 0.0f;   // unsimulated time

    glm::vec3 eye() const { return feet + glm::vec3(0.0f, EYE_HEIGHT, 0.0f); }

    // Start walking from a camera position. Lifts the body out of any ground.
    void placeAtEye(const glm::vec3& eyePos, const SolidQuery& solid);

    // `walk` is the wanted horizontal velocity in blocks/second (y is ignored).
    // Runs in fixed steps so physics does not depend on frame rate.
    void update(float deltaTime, const glm::vec3& walk, bool jump, const SolidQuery& solid);
};
