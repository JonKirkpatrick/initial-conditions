#version 410 core

#include "common/terrainPatch.glsl"

uniform mat4 u_lightViewProj;

void main() {
    gl_Position = u_lightViewProj * vec4(terrainPatchPosition() - u_cameraPos, 1.0);
}
