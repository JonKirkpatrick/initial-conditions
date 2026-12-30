#version 410 core

#include "ubos/camera.glsl"
#include "ubos/environment.glsl"
#include "common/terrain.glsl"
#include "common/water.glsl"

layout(location = X) in vec2 a_patchVertex; // Whole quads from the patch origin
layout(location = X) in vec3 a_patch;       // xy = world position of the origin, z = metres per quad

out vec3 FragPos;
out vec2 v_restXZ; // Where this bit of water would be without waves
out vec3 v_still;  // xy = how it rises, z = height without waves. inland.vert has more to say here

void main()
{
    // Odd vertices slide onto their even neighbours before the next coarser patches take over.
    // Must match SeaPatches.cpp
    vec2  xz       = a_patch.xy + a_patchVertex * a_patch.z;
    float away     = distance(xz, u_cameraPos.xz);
    float morph    = clamp((away / a_patch.z - 61.0) / 15.0, 0.0, 1.0);
    xz            -= mod(a_patchVertex, 2.0) * a_patch.z * morph;

    // Only waves that span a few quads are given shape. This depends on nothing but distance, so
    // that neighbouring patches agree. ocean.frag shades the rest
    float quad    = max(0.5, distance(xz, u_cameraPos.xz) / 30.5);
    float depth   = seaDepth(xz);
    float shelter = shoreShelter(depth);
    vec4  shore   = shoreAt(xz);

    vec3 moved = vec3(xz.x, u_seaLevel, xz.y);
    for (int i = 0; i < WAVES; ++i) {
        float waveLength = 6.2831853 / length(u_waves[i].xy);
        float height     = u_waves[i].z * shelter * openShare(shore.z, waveLength)
                         * smoothstep(2.5, 5.0, waveLength / quad);
        float phase      = wavePhase(i, xz);
        moved.xz += normalize(u_waves[i].xy) * height * cos(phase);
        moved.y  += height * sin(phase);
    }

    ShoreWave towardsShore = shoreWave(shore, xz, depth);
    if (towardsShore.steepest > 0.0)
        moved.y += towardsShore.height * smoothstep(2.5, 5.0, 6.2831853 / towardsShore.steepest / quad);

    v_restXZ    = xz;
    v_still     = vec3(0.0, 0.0, u_seaLevel);
    FragPos     = moved;
    gl_Position = worldToClip(moved);
}
