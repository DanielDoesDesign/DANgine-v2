#version 460 core
// Copies the resolved overlay (premultiplied alpha). uStraight 1: divides the alpha back out,
// for a texture ImGui draws with ordinary (straight) alpha blending.
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 oColor;

layout(binding = 0) uniform sampler2D uTex;
layout(location = 0) uniform int uStraight;
layout(location = 1) uniform float uContrast; // Renderer::setContrast (the smooth sprites stage; 1 for the overlay)

void main() {
    vec4 c = texelFetch(uTex, ivec2(vUV * vec2(textureSize(uTex, 0))), 0); // 1:1 with the viewport
    if (uContrast != 1.0 && c.a > 0.0) c.rgb = clamp((c.rgb / c.a - 0.5) * uContrast + 0.5, 0.0, 1.0) * c.a; // premultiplied
    if (uStraight != 0) c.rgb = c.a > 0.0 ? c.rgb / c.a : vec3(0.0);
    oColor = c;
}
