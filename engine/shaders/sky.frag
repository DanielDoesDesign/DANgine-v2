#version 460 core
// Procedural sky: zenith/horizon gradient quantised into bands, a sun disc with a glow,
// and blocky drifting clouds on a plane above the world. Drawn behind everything.
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 oColor;

layout(std140, binding = 4) uniform Sky {
    mat4 uInvViewProj;
    vec4 uZenith;     // rgb
    vec4 uHorizon;    // rgb
    vec4 uGround;     // rgb (below the horizon)
    vec4 uSunDir;     // xyz toward the sun, w = disc size (cos threshold)
    vec4 uSunColor;   // rgb, w = brightness (gamma)
    vec4 uClouds;     // x = cover 0..1, y = height, z = time, w = colour bands
    vec4 uCameraPos;  // xyz
    vec4 uCloudColor; // rgb
    vec4 uMode;       // x = 1: the backdrop, a screen gradient (zenith top, horizon middle, ground bottom)
};

float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float noise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}

void main() {
    if (uMode.x > 0.5) { // the backdrop: banded like the sky, from the bottom (vUV.y 0) to the top
        float bands = max(uClouds.w, 1.0);
        float y = vUV.y * 2.0 - 1.0;
        float t = floor(abs(y) * bands) / bands;
        vec3 c = y >= 0.0 ? mix(uHorizon.rgb, uZenith.rgb, t) : mix(uHorizon.rgb, uGround.rgb, t);
        oColor = vec4(pow(max(c, vec3(0.0)), vec3(1.0 / uSunColor.w)), 1.0);
        return;
    }
    vec4 far = uInvViewProj * vec4(vUV * 2.0 - 1.0, 1.0, 1.0);
    vec3 dir = normalize(far.xyz / far.w - uCameraPos.xyz);

    float bands = max(uClouds.w, 1.0);
    float up = clamp(dir.y, 0.0, 1.0);
    float t = floor(pow(up, 0.5) * bands) / bands; // banded gradient: retro
    vec3 color = dir.y >= 0.0 ? mix(uHorizon.rgb, uZenith.rgb, t) : mix(uHorizon.rgb, uGround.rgb, clamp(-dir.y * 6.0, 0.0, 1.0));

    // Sun: hard disc plus a stepped glow.
    float s = dot(dir, normalize(uSunDir.xyz));
    float glow = floor(pow(max(s, 0.0), 24.0) * 4.0) / 4.0;
    color += uSunColor.rgb * glow * 0.35;
    if (s > uSunDir.w) color = uSunColor.rgb;

    // Clouds: intersect the view ray with a plane, blocky value noise, fade at the horizon.
    if (dir.y > 0.02 && uClouds.x > 0.0) {
        vec2 p = (uCameraPos.xz + dir.xz * ((uClouds.y - uCameraPos.y) / dir.y)) / 48.0;
        p += vec2(uClouds.z * 0.02, uClouds.z * 0.007);
        p = floor(p * 16.0) / 16.0; // pixel-art cloud edges
        float n = noise(p) * 0.65 + noise(p * 2.3) * 0.35;
        float cloud = step(1.0 - uClouds.x, n) * clamp(dir.y * 5.0, 0.0, 1.0);
        vec3 cloudColor = mix(uHorizon.rgb, uCloudColor.rgb, 0.75) * (0.85 + 0.15 * step(0.5, noise(p * 4.0)));
        color = mix(color, cloudColor, cloud * 0.9);
    }
    oColor = vec4(pow(max(color, vec3(0.0)), vec3(1.0 / uSunColor.w)), 1.0); // brightness
}
