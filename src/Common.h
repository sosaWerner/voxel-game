// Common.h - the includes and constants that every other file needs.
// Nothing in here does any work; it just keeps GLFW/Vulkan/GLM configured
// the SAME way everywhere (the #defines below must be identical in every
// translation unit, which is why they live in one header).
#pragma once

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#define GLM_FORCE_RADIANS
#define GLM_FORCE_DEPTH_ZERO_TO_ONE // Vulkan's depth range is [0,1], not OpenGL's [-1,1]
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cstdint>

constexpr uint32_t WIDTH  = 800;
constexpr uint32_t HEIGHT = 600;

// How many frames may be "in flight" (being processed by the GPU) at once.
// 2 lets the CPU prepare frame N+1 while the GPU draws frame N, without the
// two drifting so far apart that input latency suffers.
constexpr int MAX_FRAMES_IN_FLIGHT = 2;
