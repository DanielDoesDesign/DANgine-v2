#version 460 core
layout(location = 0) in vec4 vColor;
layout(location = 1) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(binding = 0) uniform sampler2D uTexture;

layout(std140, binding = 3) uniform UI {
    vec4 uTarget; // xy = target size in pixels, z = 1 when this range is textured, w = 1 when its alpha blends
};

void main() {
    if (uTarget.z > 0.5) {
        vec4 texel = texture(uTexture, vUv);
        if (uTarget.w > 0.5) { // blended (straight alpha): anti-aliased edges
            outColor = texel * vColor;
            return;
        }
        if (texel.a < 0.5) discard; // cut-out, like sprites
        outColor = vec4(texel.rgb, 1.0) * vColor;
    } else {
        outColor = vColor;
    }
}
