// main.cpp - entry point only. Builds the world data, opens a window, hands
// both to the Renderer, and runs the loop. All Vulkan details live in the
// other files (see Renderer.h for the top-level picture).
#include "Common.h"
#include "Camera.h"
#include "Chunk.h"
#include "ChunkManager.h"
#include "Renderer.h"
#include "WorldGen.h"

#include <cstdlib>
#include <cstring>
#include <exception>
#include <iostream>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

// Optional command line (handy for testing and screenshots):
//   --seed N                      world seed
//   --cam x,y,z,yaw,pitch         start the camera there
int main(int argc, char** argv) {
    uint64_t seed = 1337;
    bool haveCam = false;
    float camv[5] = {};
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "--seed") && i + 1 < argc) seed = std::strtoull(argv[++i], nullptr, 10);
        else if (!std::strcmp(argv[i], "--cam") && i + 1 < argc) {
            haveCam = std::sscanf(argv[++i], "%f,%f,%f,%f,%f", &camv[0], &camv[1], &camv[2], &camv[3], &camv[4]) == 5;
        }
    }
    const TerrainGenerator terrain(seed);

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
    // Start above the ground at the origin, looking out over the land.
    inputState.camera.position = glm::vec3(0.5f, static_cast<float>(terrain.heightAt(0, 0)) + 14.0f, 0.5f);
    inputState.camera.pitch = -20.0f;
    if (haveCam) {
        inputState.camera.position = glm::vec3(camv[0], camv[1], camv[2]);
        inputState.camera.yaw = camv[3];
        inputState.camera.pitch = camv[4];
    }
    setupInput(window, inputState);

    // --- Run ---
    int exitCode = 0;
    try {
        // Scoped so the Renderer is fully destroyed BEFORE the window is.
        Renderer renderer(window);
        // Chunks stream in around the camera on worker threads (Phase 2c).
        // Everything that touches the GPU stays on this thread.
        ChunkManagerConfig cfg;
        cfg.radius = 10;            // 80 blocks of view
        cfg.yMin = 0; cfg.yMax = 7; // world is 64 blocks tall for now
        cfg.maxUploadsPerFrame = 16;
        std::cout << "World seed: " << seed << "\n";
        ChunkManager chunks([&terrain](const ChunkCoord& c) { return terrain.generate(c); }, cfg);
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
