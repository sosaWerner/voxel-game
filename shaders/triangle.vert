#version 450

layout(binding = 0) uniform UniformBufferObject {
    mat4 model;
    mat4 view;
    mat4 proj;
} ubo;

// Per-draw: where this chunk's min corner is in the world. Must match
// ChunkPushConstants in Pipeline.h.
layout(push_constant) uniform ChunkPush {
    vec3 origin;
} chunk;

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inColor;
layout(location = 2) in vec2 inUV;
layout(location = 3) in uint inLayer; // block texture array layer

layout(location = 0) out vec3 fragColor;
layout(location = 1) out vec2 fragUV;
layout(location = 2) flat out uint fragLayer; // flat: a face never blends layers

void main() {
    gl_Position = ubo.proj * ubo.view * ubo.model * vec4(inPosition + chunk.origin, 1.0);
    fragColor = inColor;
    fragUV = inUV;
    fragLayer = inLayer;
}