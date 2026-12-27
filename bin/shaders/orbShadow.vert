#version 410 core

#include "ubos/camera.glsl"
#include "orb/orbData.glsl"
#include "orb/orbAttributes.glsl"

layout(location = X) in vec3 a_cubePos;

uniform mat4 u_lightViewProj;

flat out OrbData v_orb;
out vec3 v_worldPos;

void main()
{
    OrbData orb  = readOrbAttributes();
    vec3 centre  = orb.centreAndSpeciesIdx.xyz;
    float radius = orb.forwardAndRadius.w;

    // Scale unit cube to comfortably enclose the orb volume
    vec3 worldPos = a_cubePos * radius * 1.15 + centre;

    v_worldPos   = worldPos;
    v_orb        = orb;
    gl_Position  = u_lightViewProj * vec4(worldPos - u_cameraPos, 1.0);
}
