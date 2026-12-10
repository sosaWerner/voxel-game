#include "Player.h"
#include <algorithm>
#include <cmath>

namespace {

constexpr float STEP = 1.0f / 120.0f;
constexpr float GRAVITY = 28.0f;       // blocks / s^2
constexpr float JUMP_SPEED = 8.4f;     // clears a 1-block ledge
constexpr float MAX_FALL = 50.0f;
constexpr float SKIN = 0.001f;         // gap kept between body and blocks

int floorInt(float v) { return static_cast<int>(std::floor(v)); }

bool overlaps(const glm::vec3& feet, const SolidQuery& solid) {
    const float w = Player::HALF_WIDTH;
    for (int x = floorInt(feet.x - w); x <= floorInt(feet.x + w); x++)
        for (int y = floorInt(feet.y); y <= floorInt(feet.y + Player::HEIGHT_BLOCKS); y++)
            for (int z = floorInt(feet.z - w); z <= floorInt(feet.z + w); z++)
                if (solid(x, y, z)) return true;
    return false;
}

// Moves along one axis (distance must be < 1 block). On a hit, stops flush
// against the block and returns true.
bool moveAxis(glm::vec3& feet, int axis, float distance, const SolidQuery& solid) {
    if (distance == 0.0f) return false;
    glm::vec3 next = feet;
    next[axis] += distance;
    if (!overlaps(next, solid)) { feet = next; return false; }

    const float below = axis == 1 ? 0.0f : Player::HALF_WIDTH;
    const float above = axis == 1 ? Player::HEIGHT_BLOCKS : Player::HALF_WIDTH;
    if (distance > 0.0f) {
        const float edge = std::floor(next[axis] + above) - above - SKIN;
        feet[axis] = std::max(feet[axis], edge);
    } else {
        const float edge = std::floor(next[axis] - below) + 1.0f + below + SKIN;
        feet[axis] = std::min(feet[axis], edge);
    }
    return true;
}

} // namespace

void Player::placeAtEye(const glm::vec3& eyePos, const SolidQuery& solid) {
    feet = eyePos - glm::vec3(0.0f, EYE_HEIGHT, 0.0f);
    velocityY = 0.0f;
    onGround = false;
    accumulator = 0.0f;
    for (int i = 0; i < 256 && overlaps(feet, solid); i++) feet.y = std::floor(feet.y) + 1.0f + SKIN;
}

void Player::update(float deltaTime, const glm::vec3& walk, bool jump, const SolidQuery& solid) {
    // A long stall (window drag, loading) must not turn into a huge jump.
    accumulator += std::min(deltaTime, 0.1f);
    while (accumulator >= STEP) {
        accumulator -= STEP;
        if (jump && onGround) velocityY = JUMP_SPEED;
        velocityY = std::max(velocityY - GRAVITY * STEP, -MAX_FALL);

        moveAxis(feet, 0, walk.x * STEP, solid);
        moveAxis(feet, 2, walk.z * STEP, solid);
        const bool falling = velocityY < 0.0f;
        const bool hit = moveAxis(feet, 1, velocityY * STEP, solid);
        onGround = hit && falling;
        if (hit) velocityY = 0.0f;
    }
}
