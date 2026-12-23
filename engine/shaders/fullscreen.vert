#version 460 core
// Fullscreen triangle from the vertex index; no vertex buffers.
// vUV: (0,0) bottom-left, (1,1) top-right of the screen.
layout(location = 0) out vec2 vUV;

void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    vUV = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
