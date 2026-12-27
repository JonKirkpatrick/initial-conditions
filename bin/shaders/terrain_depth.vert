#version 410 core

#include "ubos/camera.glsl"
#include "common/terrainPatch.glsl"

invariant gl_Position; // must match terrain.vert exactly

void main() {
    gl_Position = worldToClip(terrainPatchPosition());
}
