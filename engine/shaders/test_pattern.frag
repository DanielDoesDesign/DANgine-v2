#version 460 core
// Diagnostic pattern: scrolling palette bands, checker, moving disc, 1px white border.
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 oColor;

layout(std140, binding = 0) uniform Params {
    vec4 uTimeRes; // x = time, y = width, z = height
};

const vec3 kPalette[8] = vec3[8](
    vec3(0.08, 0.05, 0.12), vec3(0.27, 0.14, 0.20), vec3(0.20, 0.24, 0.43), vec3(0.31, 0.29, 0.31),
    vec3(0.52, 0.30, 0.19), vec3(0.20, 0.40, 0.16), vec3(0.82, 0.27, 0.28), vec3(0.46, 0.44, 0.38));

void main() {
    float t = uTimeRes.x;
    vec2 res = uTimeRes.yz;
    vec2 px = floor(vUV * res);

    float band = mod(floor(px.y / (res.y / 8.0)) + floor(t * 2.0), 8.0);
    vec3 c = kPalette[int(band)];

    if (mod(floor(px.x / 8.0) + floor(px.y / 8.0), 2.0) < 1.0) {
        c *= 0.75;
    }

    vec2 center = res * 0.5 + vec2(cos(t), sin(t * 1.3)) * res * vec2(0.35, 0.3);
    if (distance(px + 0.5, center) < res.y * 0.12) {
        c = vec3(0.87, 0.84, 0.36);
    }

    if (px.x < 1.0 || px.y < 1.0 || px.x >= res.x - 1.0 || px.y >= res.y - 1.0) {
        c = vec3(1.0);
    }
    oColor = vec4(c, 1.0);
}
