#version 410 core

#include "orb/orbData.glsl"
#include "orb/orbAttributes.glsl"
#include "ubos/camera.glsl"

layout(location = X) in vec3 a_cubePos;

flat out OrbData v_orb;

void main()
{
    OrbData orb    = readOrbAttributes();
    vec3 centre    = orb.centreAndSpeciesIdx.xyz;
    float radius   = orb.forwardAndRadius.w;

    // The eyes reach 1.144 radii, and point any way once the orb rolls
    vec3 worldPos  = a_cubePos * radius * 1.15 + centre;

    v_orb          = orb;
    gl_Position    = u_viewProj * vec4(worldPos, 1.0);
}