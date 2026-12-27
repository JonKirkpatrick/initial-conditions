#ifndef COMMON_TERRAIN_PATCH_GLSL
#define COMMON_TERRAIN_PATCH_GLSL

#include "common/terrain.glsl"

layout(location = X) in vec2 a_patchVertex; // whole quads from the patch origin
layout(location = X) in vec3 a_patch;       // xy = first texel in the visible grid, z = texels per quad

// World position of the current vertex. Whole texel numbers are exact in floating point,
// so neighbouring patches get identical edges and leave no gaps.
vec3 terrainPatchPosition()
{
    vec2 texel  = a_patch.xy + a_patchVertex * a_patch.z;
    vec2 gridUV = texel / float(kVisibleGridDim * kTileResolution);
    vec2 xz     = u_terrainGridWorldOrigin + texel * (u_terrainTileWorldSize / float(kTileResolution));
    return vec3(xz.x, terrainHeight(gridUV), xz.y);
}

#endif // COMMON_TERRAIN_PATCH_GLSL
