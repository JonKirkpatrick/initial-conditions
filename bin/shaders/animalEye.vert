#version 410 core

#include "orb/orbData.glsl"
#include "orb/orbAttributes.glsl"
#include "ubos/camera.glsl"

// Here OrbData is one eye: its species, the way its own middle faces, and a negative radius for the left one
layout(location = X) in vec3 a_position; // On a ball of radius 1: x = forward, y = left, z = up

flat out OrbData v_eye;
out vec3 v_unitPos;

void main()
{
    OrbData eye  = readOrbAttributes();
    mat3 basis   = mat3(eye.forwardAndRadius.xyz, -eye.rightPadded.xyz, eye.upPadded.xyz);
    v_eye        = eye;
    v_unitPos    = a_position;
    gl_Position  = worldToClip(eye.centreAndSpeciesIdx.xyz + basis * a_position * abs(eye.forwardAndRadius.w));
}
