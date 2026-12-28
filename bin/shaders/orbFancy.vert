#version 410 core

#include "orb/orbData.glsl"
#include "orb/orbAttributes.glsl"
#include "common/raySphere.glsl"
#include "ubos/orbFancy.glsl"
#include "orb/orbFancyCompound.glsl"
#include "ubos/camera.glsl"

layout(location = X) in vec3 a_cubePos;

uniform int u_hidden; // The one whose eyes the camera looks through, or -1

flat out OrbData v_orb;

void main()
{
    // For an orb fancy, the species slot of OrbData holds the character index
    OrbData orb         = readOrbAttributes();
    OrbFancyShape shape = fancy[int(orb.centreAndSpeciesIdx.w)];

    vec3 local     = shape.boundsCentre.xyz + a_cubePos * shape.boundsHalfSize.xyz * 1.02;
    vec3 worldPos  = orb.centreAndSpeciesIdx.xyz + fancyBasis(orb) * local * orb.forwardAndRadius.w;

    v_orb          = orb;
    gl_Position    = gl_InstanceID == u_hidden ? vec4(2.0, 2.0, 2.0, 1.0) : worldToClip(worldPos);
}
