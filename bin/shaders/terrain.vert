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
    gl_Position   = worldToClip(worldPos);
}
