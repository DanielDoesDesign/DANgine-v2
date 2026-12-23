#version 460 core
// 2D overlay: low-res pixel coordinates (origin top-left) to clip space.
layout(location = 0) in vec2 aPosition;
layout(location = 1) in vec4 aColor;
layout(location = 2) in vec2 aUv;

layout(std140, binding = 3) uniform UI {
    vec4 uTarget; // xy = target size in pixels, z = textured
};

layout(location = 0) out vec4 vColor;
layout(location = 1) out vec2 vUv;

void main() {
    vec2 ndc = aPosition / uTarget.xy * 2.0 - 1.0;
    gl_Position = vec4(ndc.x, -ndc.y, 0.0, 1.0);
    vColor = aColor;
    vUv = aUv;
}
