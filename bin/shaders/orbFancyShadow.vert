#version 410 core

#include "ubos/camera.glsl"
#include "orb/orbData.glsl"
#include "orb/orbAttributes.glsl"
#include "common/raySphere.glsl"
#include "ubos/orbFancy.glsl"
#include "orb/orbFancyCompound.glsl"

layout(location = X) in vec3 a_cubePos;

uniform mat4 u_lightViewProj;

flat out OrbData v_orb;
out vec3 v_worldPos;

void main()
{
    OrbData orb         = readOrbAttributes();
    OrbFancyShape shape = fancy[int(orb.centreAndSpeciesIdx.w)];

    vec3 local    = shape.boundsCentre.xyz + a_cubePos * shape.boundsHalfSize.xyz * 1.1;
    vec3 worldPos = orb.centreAndSpeciesIdx.xyz + fancyBasis(orb) * local * orb.forwardAndRadius.w;

    v_worldPos    = worldPos;
    v_orb         = orb;
    gl_Position   = u_lightViewProj * vec4(worldPos - u_cameraPos, 1.0);
}
