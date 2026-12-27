#version 410 core

#include "ubos/camera.glsl"
#include "common/terrainPatch.glsl"

out vec2  v_worldXZ;
out float v_worldY;

invariant gl_Position; // must match terrain_depth.vert exactly

void main() {
    vec3 worldPos = terrainPatchPosition();
    v_worldXZ     = worldPos.xz;
    v_worldY      = worldPos.y;
    gl_Position   = u_viewProj * vec4(worldPos, 1.0);
}
