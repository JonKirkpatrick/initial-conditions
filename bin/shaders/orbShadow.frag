#version 410 core

#include "common/raySphere.glsl"
#include "orb/orbData.glsl"
#include "orb/orbCompound.glsl"
#include "ubos/camera.glsl"
#include "common/lightDirection.glsl"

flat in OrbData v_orb;
in vec3 v_worldPos;

uniform mat4 u_lightViewProj;

void main()
{
    OrbData raw  = v_orb;
    vec3 centre  = raw.centreAndSpeciesIdx.xyz;
    vec3 forward = raw.forwardAndRadius.xyz;
    float radius = raw.forwardAndRadius.w;
    vec3 right   = raw.rightPadded.xyz;
    vec3 up      = raw.upPadded.xyz;

    OrbEyeGeometry eyes = deriveOrbEyeGeometry(centre, forward, right, up, radius);

    Ray ray;
    ray.dir    = lightDirection(u_lightViewProj);
    ray.origin = v_worldPos + ray.dir * 0.01;

    OrbCompoundHit compound = intersectOrbCompound(ray, centre, radius, eyes);

    if (!compound.hit.hit) discard;

    vec4 clipPos = u_lightViewProj * vec4(compound.hit.pos - u_cameraPos, 1.0);
    gl_FragDepth = (clipPos.z / clipPos.w) * 0.5 + 0.5;
}