// main.cpp - entry point only. Builds the world data, opens a window, hands
// both to the Renderer, and runs the loop. All Vulkan details live in the
// other files (see Renderer.h for the top-level picture).
#include "Common.h"
#include "Camera.h"
#include "Chunk.h"
#include "Renderer.h"

#include <exception>
#include <iostream>
#include <utility>
#include <vector>

int main() {
    // --- World data (CPU side) ---
    // Temporary test world: a 3x3 field of flat platforms, plus one all-air
    // chunk above the middle to exercise the empty-mesh path (it must create
    // no GPU buffers and draw nothing).
    struct TestChunk { ChunkCoord coord; std::vector<Vertex> vertices; std::vector<uint32_t> indices; };
    std::vector<TestChunk> world;
    for (int cz = -1; cz <= 1; cz++) {
        for (int cx = -1; cx <= 1; cx++) {
            TestChunk t{ {cx, 0, cz}, {}, {} };
            generateChunkMesh(generateTestChunk(t.coord), t.vertices, t.indices);
            world.push_back(std::move(t));
        }
    }
    {
        TestChunk t{ {0, 1, 0}, {}, {} };
        generateChunkMesh(Chunk{}, t.vertices, t.indices); // all air -> empty
        world.push_back(std::move(t));
    }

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
        for (const TestChunk& t : world) {
            renderer.setChunkMesh(t.coord, t.vertices, t.indices);
        }
        std::cout << "Chunks submitted: " << world.size() << ", with GPU meshes: "
                  << renderer.chunkMeshes().meshCount() << "\n";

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
