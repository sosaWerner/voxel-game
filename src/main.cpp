// main.cpp - entry point only. Builds the world data, opens a window, hands
// both to the Renderer, and runs the loop. All Vulkan details live in the
// other files (see Renderer.h for the top-level picture).
#include "Common.h"
#include "Camera.h"
#include "Chunk.h"
#include "ChunkManager.h"
#include "Renderer.h"

#include <exception>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

int main() {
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
        Renderer renderer(window);
        // Chunks stream in around the camera on worker threads (Phase 2c).
        // Everything that touches the GPU stays on this thread.
        ChunkManager chunks([](const ChunkCoord& c) { return generateTestChunk(c); });
        std::cout << "Chunk workers: " << chunks.threadCount() << "\n";
        ChunkManager::Output chunkOut;
        double titleTimer = 0.0;

        double lastTime = glfwGetTime();
        while (!glfwWindowShouldClose(window)) {
            const double now = glfwGetTime();
            const float deltaTime = static_cast<float>(now - lastTime);
            lastTime = now;

            glfwPollEvents();
            processInput(window, inputState.camera, deltaTime);

            chunks.update(inputState.camera.position, chunkOut);
            for (const ChunkCoord& c : chunkOut.removed) renderer.removeChunkMesh(c);
            if (!chunkOut.uploads.empty()) renderer.applyMeshUpdates(chunkOut.uploads); // one batched upload
            chunkOut.removed.clear();
            chunkOut.uploads.clear();

            renderer.drawFrame(inputState.camera, inputState.framebufferResized);

            titleTimer += deltaTime;
            if (titleTimer >= 0.5) {
                titleTimer = 0.0;
                const ChunkManagerStats st = chunks.stats();
                glfwSetWindowTitle(window, ("Voxel Game | chunks " + std::to_string(st.loaded) +
                    " | meshes " + std::to_string(renderer.chunkMeshes().meshCount()) +
                    " | drawn " + std::to_string(renderer.lastDrawnChunks()) +
                    " | in flight " + std::to_string(st.inFlight)).c_str());
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        exitCode = -1;
    }

    glfwDestroyWindow(window);
    glfwTerminate();
    return exitCode;
}
