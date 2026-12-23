#version 450
// Prefix for SDL_GPU / SPIR-V (prepended at build time before glslangValidator).
// SDL_GPU binding rules: fragment samplers set 2, fragment uniforms set 3.
#define LOC(n) layout(location = n)
#define UBO(set_, binding_) layout(std140, set = set_, binding = binding_)
#define SAMPLER(set_, binding_) layout(set = set_, binding = binding_)
#define VERTEX_ID gl_VertexIndex
#define FLIP_V 1
