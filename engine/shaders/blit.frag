// Upscales the low-res target. Nearest filtering comes from the sampler.
LOC(0) in vec2 vUV;
LOC(0) out vec4 oColor;

SAMPLER(2, 0) uniform sampler2D uTex;

void main() {
    vec2 uv = vUV;
#if FLIP_V
    uv.y = 1.0 - uv.y; // SDL_GPU textures have a top-left origin
#endif
    oColor = vec4(texture(uTex, uv).rgb, 1.0);
}
