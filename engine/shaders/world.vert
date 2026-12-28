#version 460 core
// World geometry: transforms vertices, passes UV, baked vertex light, view depth and world position.
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec4 aColor;

layout(std140, binding = 1) uniform WorldVS { // per camera
    mat4 uViewProj;
};
layout(location = 0) uniform mat4 uModel; // per draw: a plain uniform, not a buffer rewrite (cheap on every driver)

layout(location = 0) out vec2 vUV;
layout(location = 1) out vec4 vColor;
layout(location = 2) out float vDepth;
layout(location = 3) out vec3 vWorld;
layout(location = 4) out vec3 vNormal; // world space, for the world light

void main() {
    vec4 world = uModel * vec4(aPosition, 1.0);
    gl_Position = uViewProj * world;
    vUV = aUV;
    vColor = aColor;
    vDepth = gl_Position.w; // view-space distance along the view axis
    vWorld = world.xyz;
    vNormal = mat3(uModel) * aNormal;
}
