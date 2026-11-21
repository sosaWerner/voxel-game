#version 450

layout(binding = 1) uniform sampler2DArray texSampler; // one layer per block tile

layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec2 fragUV;
layout(location = 2) flat in uint fragLayer;

layout(location = 0) out vec4 outColor;

void main() {
    outColor = texture(texSampler, vec3(fragUV, float(fragLayer))) * vec4(fragColor, 1.0);
}
