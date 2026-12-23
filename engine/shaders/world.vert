#version 460 core
// World geometry: transforms vertices, passes UV, baked vertex light and view depth.
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec4 aColor;

layout(std140, binding = 1) uniform WorldVS {
    mat4 uViewProj;
    mat4 uModel;
};

layout(location = 0) out vec2 vUV;
layout(location = 1) out vec4 vColor;
layout(location = 2) out float vDepth;

void main() {
    vec4 world = uModel * vec4(aPosition, 1.0);
    gl_Position = uViewProj * world;
    vUV = aUV;
    vColor = aColor;
    vDepth = gl_Position.w; // view-space distance along the view axis
}
