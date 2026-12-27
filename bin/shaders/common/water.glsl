#ifndef WATER_GLSL
#define WATER_GLSL

#ifdef COMMON_TERRAIN_GLSL // Only the sea itself needs its waves

// ================== WAVES ==================
// WaterSurface.cpp works these out from the wind. Their phase is counted from a point near the
// camera, which keeps it precise anywhere in the world

const int WAVES = 14; // Must match WaterSurface.h

uniform vec4  u_waves[WAVES]; // xy = direction times radians per metre, z = height, w = phase at u_waveOrigin
uniform vec2  u_waveOrigin;
uniform float u_seaLevel;

float wavePhase(int i, vec2 xz)
{
    return dot(u_waves[i].xy, xz - u_waveOrigin) + u_waves[i].w;
}

// ================== SHORE ==================

// Metres of still water at a place. The height data knows nothing below the real sea, so away from
// the coast this is always the same few metres
float seaDepth(vec2 xz)
{
    vec2 gridUV;
    return u_seaLevel - (worldXZToGridUV(xz, gridUV) ? terrainHeight(gridUV) : 0.0);
}

// Must match WaterSurface::surfaceAt, which orbs float on.
// Share of their height that waves keep. That few metres counts as the open sea
float shoreShelter(float depth)
{
    return mix(0.3, 1.0, smoothstep(0.0, u_seaLevel * 0.95, depth));
}

#endif // COMMON_TERRAIN_GLSL

// ================== REFLECTED SKY ==================
// The whole sky above the camera in one round picture, straight up in the middle and the horizon
// around the edge

const float SKY_MAP_REACH = 1.1; // The horizon lies this much inside the edge

vec3 skyMapDirection(vec2 ndc)
{
    vec2  p = ndc * SKY_MAP_REACH;
    float r = dot(p, p);
    // Outside the horizon the sky is mirrored, so that blurring the map brings in nothing dark
    return vec3(2.0 * p.x, abs(1.0 - r), 2.0 * p.y) / (1.0 + r);
}

vec2 skyMapPlace(vec3 direction)
{
    return direction.xz / (1.0 + direction.y) / SKY_MAP_REACH * 0.5 + 0.5;
}

#endif // WATER_GLSL
