// main.cpp - entry point only. Builds the world data, opens a window, hands
// both to the Renderer, and runs the loop. All Vulkan details live in the
// other files (see Renderer.h for the top-level picture).
#include "Common.h"
#include "Camera.h"
#include "Chunk.h"
#include "Renderer.h"

#include <exception>
#include <iostream>
#include <vector>

int main() {
    // --- World data (CPU side) ---
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    Chunk testChunk = generateTestChunk();
    generateChunkMesh(testChunk, vertices, indices);
    std::cout << "Chunk mesh generated: " << vertices.size() << " vertices, "
              << indices.size() << " indices.\n";

    // --- Window ---
    if (!glfwInit()) {
        std::cerr << "Failed to initialize GLFW\n";
        return -1;
    }
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API); // we use Vulkan, not OpenGL

    GLFWwindow* window = glfwCreateWindow(WIDTH, HEIGHT, "Voxel Game", nullptr, nullptr);
    if (!window) {
        std::cerr << "Failed to create GLFW window\n";
        glfwTerminate();
        return -1;
    }

    InputState inputState{};
    setupInput(window, inputState);

    // --- Run ---
    int exitCode = 0;
    try {
        // Scoped so the Renderer is fully destroyed BEFORE the window is.
        Renderer renderer(window, vertices, indices);

        double lastTime = glfwGetTime();
        while (!glfwWindowShouldClose(window)) {
            const double now = glfwGetTime();
            const float deltaTime = static_cast<float>(now - lastTime);
            lastTime = now;

            glfwPollEvents();
            processInput(window, inputState.camera, deltaTime);
            renderer.drawFrame(inputState.camera, inputState.framebufferResized);
        }
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        exitCode = -1;
    }

    glfwDestroyWindow(window);
    glfwTerminate();
    return exitCode;
}
