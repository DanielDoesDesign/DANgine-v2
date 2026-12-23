// Fullscreen triangle from the vertex index; no vertex buffers.
// vUV: (0,0) bottom-left, (1,1) top-right of the screen.
LOC(0) out vec2 vUV;

void main() {
    vec2 p = vec2(float((VERTEX_ID << 1) & 2), float(VERTEX_ID & 2));
    vUV = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
