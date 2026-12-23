#version 330 core
// Prefix for OpenGL (prepended at runtime by the GL backend).
#define LOC(n)
#define UBO(set_, binding_) layout(std140)
#define SAMPLER(set_, binding_)
#define VERTEX_ID gl_VertexID
#define FLIP_V 0
