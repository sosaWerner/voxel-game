#include "Camera.h"
#include <cmath>

void Camera::updateVectors() {
    const float yawRad   = glm::radians(yaw);
    const float pitchRad = glm::radians(pitch);
    glm::vec3 newFront;
    newFront.x = std::cos(yawRad) * std::cos(pitchRad);
    newFront.y = std::sin(pitchRad);
    newFront.z = std::sin(yawRad) * std::cos(pitchRad);
    front = glm::normalize(newFront);
}

namespace {

void mouseCallback(GLFWwindow* window, double xpos, double ypos) {
    auto* input = static_cast<InputState*>(glfwGetWindowUserPointer(window));

    if (input->firstMouse) {
        input->lastX = xpos;
        input->lastY = ypos;
        input->firstMouse = false;
    }

    float xoffset = static_cast<float>(xpos - input->lastX);
    float yoffset = static_cast<float>(input->lastY - ypos); // reversed: screen Y grows downward
    input->lastX = xpos;
    input->lastY = ypos;

    Camera& cam = input->camera;
    cam.yaw   += xoffset * cam.mouseSensitivity;
    cam.pitch += yoffset * cam.mouseSensitivity;

    // Clamp so looking straight up/down can't flip the camera upside down.
    if (cam.pitch >  89.0f) cam.pitch =  89.0f;
    if (cam.pitch < -89.0f) cam.pitch = -89.0f;

    cam.updateVectors();
}

void framebufferResizeCallback(GLFWwindow* window, int, int) {
    auto* input = static_cast<InputState*>(glfwGetWindowUserPointer(window));
    input->framebufferResized = true;
}

} // namespace

void setupInput(GLFWwindow* window, InputState& input) {
    // Apply the starting yaw/pitch right away so the camera really does
    // launch tilted down (before, `front` stayed at its default until the
    // first mouse movement).
    input.camera.updateVectors();

    glfwSetWindowUserPointer(window, &input);
    glfwSetFramebufferSizeCallback(window, framebufferResizeCallback);

    // Hide + lock the cursor and feed raw deltas to mouseCallback.
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    glfwSetCursorPosCallback(window, mouseCallback);
}

void processInput(GLFWwindow* window, Camera& camera, float deltaTime) {
    // Hold Left Ctrl to move 5x faster (the world is big now).
    const float boost = glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS ? 5.0f : 1.0f;
    const float velocity = camera.moveSpeed * boost * deltaTime;
    const glm::vec3 right = glm::normalize(glm::cross(camera.front, camera.up));

    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS)          camera.position += camera.front * velocity;
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)          camera.position -= camera.front * velocity;
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS)          camera.position -= right * velocity;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS)          camera.position += right * velocity;
    if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS)      camera.position += camera.up * velocity;
    if (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS) camera.position -= camera.up * velocity;
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)     glfwSetWindowShouldClose(window, true);
}

glm::vec3 walkInput(GLFWwindow* window, const Camera& camera) {
    // Flatten the view direction so looking down does not slow you.
    const float yawRad = glm::radians(camera.yaw);
    const glm::vec3 forward(std::cos(yawRad), 0.0f, std::sin(yawRad));
    const glm::vec3 right(-forward.z, 0.0f, forward.x);

    glm::vec3 dir(0.0f);
    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) dir += forward;
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) dir -= forward;
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) dir -= right;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) dir += right;
    if (glm::dot(dir, dir) < 0.01f) return glm::vec3(0.0f);

    const bool sprint = glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS;
    return glm::normalize(dir) * (sprint ? 7.0f : 4.5f);
}
