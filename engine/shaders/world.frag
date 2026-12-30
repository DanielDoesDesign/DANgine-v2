#version 460 core
// Textured, vertex-lit, fogged. Distance fog plus a volumetric haze: denser low down, and lit
// by nearby lights (light scattered along the view ray, so torches glow through the air).
// Fog and glow are quantised into bands like Doom's light diminishing, which reads as
// "old school" at low resolution.
layout(location = 0) in vec2 vUV;
layout(location = 1) in vec4 vColor;
layout(location = 2) in float vDepth;
layout(location = 3) in vec3 vWorld;
layout(location = 4) in vec3 vNormal;
layout(location = 0) out vec4 oColor;

layout(binding = 0) uniform sampler2D uTex;

layout(std140, binding = 2) uniform WorldFS { // per camera / fog change
    vec4 uFogColor;  // rgb
    vec4 uFogParams; // x = start, y = end, z = light levels (0 = smooth), w = brightness (gamma)
    vec4 uAmbient;   // rgb: the world light on lit meshes
    vec4 uSunColor;  // rgb
    vec4 uToSun;     // xyz
    vec4 uView;      // xyz the camera's forward, w = 1: fog measured along it (orthographic)
};
layout(location = 1) uniform vec4 uTint; // per draw: light/colour for dynamic objects
layout(location = 2) uniform float uFlash; // per draw: 0..1 towards white (a sprite's hit flash)
layout(location = 3) uniform float uCoverage; // per draw: 1 solid; less keeps that share of pixels (ordered dither)
layout(location = 4) uniform float uLit; // per draw: 1 lights the mesh with the world light (MeshData::lit); 0 baked
// The smooth sprites stage (SpriteStyle::smooth): drawn at window resolution after the upscale. Its art
// is sampled as hard texels at any scale (no shimmer as it moves by fractions of one), and a pixel is
// dropped where the world frame's depth there is nearer (the world hides the player as before).
layout(location = 5) uniform int uSmooth;
layout(location = 6) uniform vec4 uFrameRect; // the whole world frame in this target's pixels: x, y (bottom-left), w, h
layout(location = 7) uniform vec2 uFrameSize; // the world frame in its own texels
layout(binding = 1) uniform sampler2D uSceneDepth; // the world frame's depth
layout(location = 8) uniform float uDepthBias; // depth a sprite may lie behind the frame's texel and still show (its feet on the ground)
layout(location = 9) uniform float uOpacity; // per draw: below 1 an alpha-blended mesh (drawMeshBlended); its output alpha

layout(std140, binding = 5) uniform Volume {
    vec4 uCamera;  // xyz, w = time
    vec4 uVolume;  // density, heightBase, heightFalloff, scatter
    vec4 uCounts;  // x = lights
    vec4 uLightPos[16];   // xyz, w = radius
    vec4 uLightColor[16]; // rgb
};

layout(std140, binding = 6) uniform Lights { // the point and spot lights on lit meshes
    vec4 uLightCount;       // x = lights
    vec4 uPointPos[32];     // xyz, w = radius
    vec4 uPointColor[32];   // rgb, w = 1 spot
    vec4 uSpotDir[32];      // xyz, w = cos outer
    vec4 uSpotCone[32];     // x = cos inner
};

float band(float v, float levels) {
    return levels > 0.5 ? floor(v * levels + 0.5) / levels : v;
}

void main() {
    if (uCoverage < 1.0) { // Bayer 4x4 screen-door: see-through without blending or sorting
        const float bayer[16] = float[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
        ivec2 p = ivec2(gl_FragCoord.xy) & 3;
        if (uCoverage <= (bayer[p.y * 4 + p.x] + 0.5) / 16.0) discard;
    }
    vec2 uv = vUV;
    if (uSmooth == 1) {
        vec2 size = vec2(textureSize(uTex, 0));
        vec2 px = vUV * size;
        vec2 seam = floor(px + 0.5);
        uv = (seam + clamp((px - seam) / max(fwidth(px), vec2(1e-5)), -0.5, 0.5)) / size;
        vec2 at = (gl_FragCoord.xy - uFrameRect.xy) / uFrameRect.zw * uFrameSize;
        ivec2 texel = clamp(ivec2(floor(at)), ivec2(0), ivec2(uFrameSize) - 1);
        if (gl_FragCoord.z > texelFetch(uSceneDepth, texel, 0).r + uDepthBias) discard;
    }
    vec4 tex = texture(uTex, uv);
    if (tex.a < 0.5) {
        discard; // cut-out transparency
    }
    vec3 light = vec3(1.0);
    if (uLit > 0.5) {
        vec3 n = normalize(vNormal);
        light = uAmbient.rgb + uSunColor.rgb * max(dot(n, uToSun.xyz), 0.0);
        int lights = int(uLightCount.x);
        for (int i = 0; i < lights; ++i) {
            vec3 toLight = uPointPos[i].xyz - vWorld;
            float d = length(toLight);
            float r = uPointPos[i].w;
            if (d >= r) continue;
            vec3 l = toLight / max(d, 1e-4);
            float falloff = 1.0 - d / r;
            falloff *= falloff;
            float lambert = max(dot(n, l), 0.0);
            float cone = 1.0;
            if (uPointColor[i].w > 0.5) cone = smoothstep(uSpotDir[i].w, uSpotCone[i].x, dot(-l, uSpotDir[i].xyz));
            light += uPointColor[i].rgb * band(falloff, uFogParams.z) * lambert * cone;
        }
    }
    vec3 color = mix(tex.rgb * vColor.rgb * light * uTint.rgb, vec3(1.0), uFlash);
    float levels = uFogParams.z;

    vec3 ray = vWorld - uCamera.xyz;
    float dist = max(length(ray), 1e-4);
    vec3 dir = ray / dist;

    // Distance fog, and height haze: density d(y) = density * exp(-falloff * (y - base)),
    // integrated along the ray from the eye to this point.
    float depth = uView.w > 0.5 ? dot(ray, uView.xyz) : vDepth; // an orthographic view: along its axis
    float fog = clamp((depth - uFogParams.x) / max(uFogParams.y - uFogParams.x, 0.001), 0.0, 1.0);
    float density = uVolume.x;
    if (density > 0.0) {
        float fall = max(uVolume.z, 1e-3);
        float dy = ray.y * fall;
        float along = abs(dy) > 1e-3 ? (1.0 - exp(-dy)) / dy : 1.0;
        float optical = density * exp(-fall * (uCamera.y - uVolume.y)) * dist * along;
        fog = 1.0 - (1.0 - fog) * exp(-optical);
    }
    fog = band(fog, levels);

    // In-scattering: for each light, the integral of 1 / (distance to the light)^2 along the
    // ray (closed form), windowed by the light's radius; flickers a little like a flame.
    vec3 glow = vec3(0.0);
    int count = int(uCounts.x);
    for (int i = 0; i < count; ++i) {
        vec3 toLight = uLightPos[i].xyz - uCamera.xyz;
        float t = dot(toLight, dir);
        float h = max(length(toLight - dir * t), 0.12);
        float sum = (atan((dist - t) / h) - atan(-t / h)) / h;
        float radius = uLightPos[i].w;
        float window = clamp(1.0 - h / radius, 0.0, 1.0);
        float flicker = 0.9 + 0.1 * sin(uCamera.w * 7.0 + float(i) * 1.7) * sin(uCamera.w * 3.1 + float(i));
        glow += uLightColor[i].rgb * (sum * window * window * flicker);
    }
    glow *= uVolume.w * 0.12;
    float g = max(glow.r, max(glow.g, glow.b));
    if (g > 0.0) {
        glow *= band(min(g, 1.0), levels * 2.0) / g; // banded halos, capped
    }

    vec3 lit = max(mix(color, uFogColor.rgb, fog) + glow, vec3(0.0));
    oColor = vec4(pow(lit, vec3(1.0 / uFogParams.w)), uOpacity); // brightness
}
