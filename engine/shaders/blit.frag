#version 460 core
// Upscales the low-res frame into the window's viewport (Renderer::setBlit): the part uSource of it,
// nearest, or smooth-pixel filtered.
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 oColor;

layout(binding = 0) uniform sampler2D uTex; // the target; the frame fills its bottom-left uRegion
layout(location = 0) uniform vec4 uSource;  // shown part: x, y (from the bottom), w, h in frame pixels
layout(location = 1) uniform vec2 uRegion;  // the frame's size in pixels
layout(location = 2) uniform int uFilter;   // 0 nearest, 1 smooth pixel (needs a bilinear sampler)
layout(location = 3) uniform float uContrast; // Renderer::setContrast: away from mid-grey, 1 = as made
layout(location = 4) uniform int uAlpha;      // 1: keep the source's alpha (upscaleSubViewport's blend), 0: opaque

vec3 contrast(vec3 c) { return clamp((c - 0.5) * uContrast + 0.5, 0.0, 1.0); }

void main() {
    vec2 tx = uSource.xy + vUV * uSource.zw; // frame pixel coordinate
    if (uFilter == 0) {
        vec4 c = texelFetch(uTex, clamp(ivec2(floor(tx)), ivec2(0), ivec2(uRegion) - 1), 0);
        oColor = vec4(contrast(c.rgb), uAlpha == 1 ? c.a : 1.0);
        return;
    }
    // Smooth pixel, after t3ssel8r (https://youtu.be/d6tp43wZqps): sample each texel's centre, except
    // within one screen pixel of its edge, where the bilinear sample slides to the next texel. Pixels
    // stay hard, edges are antialiased, and a sub-pixel shift of uSource moves the picture smoothly.
    vec2 box = clamp(fwidth(tx), 1e-5, 1.0); // texels per screen pixel
    vec2 t = tx - 0.5 * box;
    vec2 offset = smoothstep(vec2(1.0) - box, vec2(1.0), fract(t));
    vec2 p = clamp(floor(t) + 0.5 + offset, vec2(0.5), uRegion - 0.5); // never into the storage beyond the frame
    vec4 c = textureLod(uTex, p / vec2(textureSize(uTex, 0)), 0.0);
    oColor = vec4(contrast(c.rgb), uAlpha == 1 ? c.a : 1.0);
}
