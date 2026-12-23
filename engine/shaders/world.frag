#version 460 core
// Textured, vertex-lit, distance-fogged. Fog is quantised into bands like Doom's
// light diminishing, which reads as "old school" at low resolution.
layout(location = 0) in vec2 vUV;
layout(location = 1) in vec4 vColor;
layout(location = 2) in float vDepth;
layout(location = 0) out vec4 oColor;

layout(binding = 0) uniform sampler2D uTex;

layout(std140, binding = 2) uniform WorldFS {
    vec4 uFogColor;  // rgb
    vec4 uFogParams; // x = start, y = end, z = light levels (0 = smooth)
    vec4 uTint;      // per draw: light/colour for dynamic objects
};

void main() {
    vec4 tex = texture(uTex, vUV);
    if (tex.a < 0.5) {
        discard; // cut-out transparency
    }
    vec3 color = tex.rgb * vColor.rgb * uTint.rgb;

    float fog = clamp((vDepth - uFogParams.x) / max(uFogParams.y - uFogParams.x, 0.001), 0.0, 1.0);
    float levels = uFogParams.z;
    if (levels > 0.5) {
        fog = floor(fog * levels + 0.5) / levels;
    }
    oColor = vec4(mix(color, uFogColor.rgb, fog), 1.0);
}
