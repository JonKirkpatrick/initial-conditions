#ifndef COMMON_TERRAIN_PATCH_GLSL
#define COMMON_TERRAIN_PATCH_GLSL

#include "ubos/camera.glsl"
#include "common/terrain.glsl"

layout(location = X) in vec2 a_patchVertex; // whole quads from the patch origin
layout(location = X) in vec3 a_patch;       // xy = first texel in the visible grid, z = texels per quad
layout(location = X) in vec2 a_morphRange;  // distances where blending to the next coarser mesh starts and ends

// World position of the current vertex.
//
// With distance, every odd vertex slides onto its even neighbour. Once the slide is complete
// the patch has the shape of the next coarser mesh, so switching to that mesh is invisible and
// their edges meet. Whole texel numbers are exact in floating point, so edges match exactly.
vec3 terrainPatchPosition()
{
    float texelWorldSize = u_terrainTileWorldSize / float(kTileResolution);

    vec2  texel    = a_patch.xy + a_patchVertex * a_patch.z;
    float distance = distance(u_terrainGridWorldOrigin + texel * texelWorldSize, u_cameraPos.xz);
    float morph    = clamp((distance - a_morphRange.x) / (a_morphRange.y - a_morphRange.x), 0.0, 1.0);
    texel         -= mod(a_patchVertex, 2.0) * a_patch.z * morph;

    vec2 gridUV = texel / float(kVisibleGridDim * kTileResolution);
    vec2 xz     = u_terrainGridWorldOrigin + texel * texelWorldSize;
    return vec3(xz.x, terrainHeight(gridUV), xz.y);
}

#endif // COMMON_TERRAIN_PATCH_GLSL
