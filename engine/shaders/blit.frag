#version 460 core
// Upscales the low-res target. Nearest filtering comes from the texture parameters.
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 oColor;

layout(binding = 0) uniform sampler2D uTex;

void main() {
    oColor = vec4(texture(uTex, vUV).rgb, 1.0);
}
