#version 460 core
// Overlay meshes: colour x (ambient + a fixed light from over the viewer's shoulder).
layout(location = 0) in vec3 vNormal;
layout(location = 1) in vec4 vColor;
layout(location = 0) out vec4 oColor;

layout(location = 2) uniform vec4 uColor;
layout(location = 3) uniform vec3 uLightDir; // world space, toward the light
layout(location = 4) uniform int uFlat;       // 1: wire lines, the colour as is; 2: a line list's, times its vertex colour (draw.h's batch)

void main() {
    if (uFlat == 1) {
        oColor = uColor;
        return;
    }
    if (uFlat == 2) {
        oColor = uColor * vColor;
        return;
    }
    vec3 n = normalize(vNormal);
    float light = 0.55 + 0.45 * max(dot(n, uLightDir), 0.0);
    vec4 c = uColor * vColor;
    oColor = vec4(c.rgb * light, c.a);
}
