#version 460 core
// Overlay meshes (editor gizmos): drawn at the window's resolution over the frame. Plain
// uniforms per draw (no buffer rewrites).
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec4 aColor;

layout(location = 0) uniform mat4 uModel;
layout(location = 1) uniform mat4 uViewProj; // the camera current when the mesh was queued

layout(location = 0) out vec3 vNormal; // world space
layout(location = 1) out vec4 vColor;
layout(location = 2) out vec2 vUV;

void main() {
    gl_Position = uViewProj * (uModel * vec4(aPosition, 1.0));
    vNormal = transpose(inverse(mat3(uModel))) * aNormal; // survives non-uniform scale
    vColor = aColor;
    vUV = aUV;
}
