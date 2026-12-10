// Camera.h - the player's camera plus keyboard/mouse handling.
#pragma once
#include "Common.h"

struct Camera {
    glm::vec3 position = glm::vec3(4.0f, 6.0f, 14.0f);
    glm::vec3 front    = glm::vec3(0.0f, 0.0f, -1.0f);
    glm::vec3 up       = glm::vec3(0.0f, 1.0f, 0.0f);
    float yaw   = -90.0f; // -90 so the camera starts facing -Z, not +X
    float pitch = -30.0f; // tilted down so the platform is in view on launch
    float moveSpeed = 8.0f;
    float mouseSensitivity = 0.1f;

    glm::mat4 getViewMatrix() const {
        return glm::lookAt(position, position + front, up);
    }

    // Rebuilds `front` from yaw/pitch - call after changing either.
    void updateVectors();
};

// GLFW allows only ONE user-pointer per window, so everything its callbacks
// need lives together here.
struct InputState {
    bool framebufferResized = false;
    Camera camera;
    double lastX = WIDTH / 2.0;
    double lastY = HEIGHT / 2.0;
    bool firstMouse = true; // avoids a big jump on the very first mouse event
};

// Hooks `input` up to the window: user pointer, resize callback, mouse
// callback, and cursor capture. `input` must outlive the window.
void setupInput(GLFWwindow* window, InputState& input);

// Walk mode: the horizontal velocity the WASD keys ask for (Ctrl = sprint).
glm::vec3 walkInput(GLFWwindow* window, const Camera& camera);

// Polled every frame (not callback-driven) so movement is smooth, frame-rate
// independent via deltaTime, and several keys can be held at once.
void processInput(GLFWwindow* window, Camera& camera, float deltaTime);
