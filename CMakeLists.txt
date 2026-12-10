cmake_minimum_required(VERSION 3.20)
project(voxel_game)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Default to an optimized build. With no build type set, compilers use -O0
# (no optimization at all), which makes even the mesher needlessly slow.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Vulkan validation layers: ON by default (readable errors while developing).
# Turn off for a "shipping" build:  cmake -DVOXEL_VALIDATION=OFF ..
option(VOXEL_VALIDATION "Enable Vulkan validation layers" ON)

find_package(Vulkan REQUIRED)
find_package(glfw3 REQUIRED)
find_package(glm REQUIRED)
find_package(Threads REQUIRED) # needed by the upcoming ThreadPool / ChunkManager

# glslc compiles the shaders to SPIR-V automatically on every build.
find_program(GLSLC glslc REQUIRED)

set(SHADER_SOURCES
    ${CMAKE_SOURCE_DIR}/shaders/triangle.vert
    ${CMAKE_SOURCE_DIR}/shaders/triangle.frag
)

foreach(SHADER ${SHADER_SOURCES})
    get_filename_component(SHADER_NAME ${SHADER} NAME)
    set(SPIRV ${CMAKE_BINARY_DIR}/shaders/${SHADER_NAME}.spv)
    add_custom_command(
        OUTPUT ${SPIRV}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/shaders
        COMMAND ${GLSLC} ${SHADER} -o ${SPIRV}
        DEPENDS ${SHADER}
        COMMENT "Compiling shader ${SHADER_NAME}"
    )
    list(APPEND SPIRV_BINARY_FILES ${SPIRV})
endforeach()

add_custom_target(Shaders DEPENDS ${SPIRV_BINARY_FILES})

# Optional sanitizers for finding memory errors / data races:
#   cmake -DVOXEL_SANITIZE=address ..   or   -DVOXEL_SANITIZE=thread ..
set(VOXEL_SANITIZE "" CACHE STRING "address, thread or empty")
if(VOXEL_SANITIZE)
    add_compile_options(-fsanitize=${VOXEL_SANITIZE} -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=${VOXEL_SANITIZE})
endif()

add_executable(voxel_game
    src/main.cpp
    src/VulkanContext.cpp
    src/SwapChain.cpp
    src/Pipeline.cpp
    src/Buffers.cpp
    src/TextureArray.cpp
    src/Blocks.cpp
    src/Camera.cpp
    src/Player.cpp
    src/Chunk.cpp
    src/ChunkMeshes.cpp
    src/ChunkManager.cpp
    src/WorldGen.cpp
    src/VmaImpl.cpp
    src/Renderer.cpp
)
add_dependencies(voxel_game Shaders)

target_link_libraries(voxel_game Vulkan::Vulkan glfw glm::glm Threads::Threads)
# external/ holds the vendored single-header libs (stb_image, VMA). SYSTEM
# keeps their warnings out of our -Wall -Wextra output.
target_include_directories(voxel_game SYSTEM PRIVATE external)
target_include_directories(voxel_game PRIVATE src)
target_compile_definitions(voxel_game PRIVATE
    SHADER_DIR="${CMAKE_BINARY_DIR}/shaders/"
    ASSET_DIR="${CMAKE_SOURCE_DIR}/assets/textures/blocks/"
)
if(VOXEL_VALIDATION)
    target_compile_definitions(voxel_game PRIVATE ENABLE_VALIDATION)
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(voxel_game PRIVATE -Wall -Wextra)
endif()

# Headless tests (mesher + ChunkManager threading). No window or GPU needed.
option(VOXEL_TESTS "Build headless tests" ON)
if(VOXEL_TESTS)
    add_executable(voxel_tests
        tests/voxel_tests.cpp src/Chunk.cpp src/Blocks.cpp src/ChunkManager.cpp src/WorldGen.cpp src/Player.cpp)
    target_link_libraries(voxel_tests Vulkan::Vulkan glfw glm::glm Threads::Threads)
    target_include_directories(voxel_tests PRIVATE src)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(voxel_tests PRIVATE -Wall -Wextra)
    endif()
    enable_testing()
    add_test(NAME voxel_tests COMMAND voxel_tests)
endif()

# worldmap: top-down terrain map as an image (no GPU needed), for tuning world generation.
add_executable(worldmap tools/worldmap.cpp src/WorldGen.cpp src/Chunk.cpp src/Blocks.cpp)
target_link_libraries(worldmap Vulkan::Vulkan glfw glm::glm)
target_include_directories(worldmap PRIVATE src)
