#version 410 core

#include "common/raySphere.glsl"
#include "orb/orbData.glsl"
#include "ubos/orbFancy.glsl"
#include "orb/orbFancyCompound.glsl"
#include "ubos/camera.glsl"
#include "common/lightDirection.glsl"

flat in OrbData v_orb;
in vec3 v_worldPos;

uniform mat4 u_lightViewProj;

void main()
{
    OrbFancyShape shape = fancy[int(v_orb.centreAndSpeciesIdx.w)];
    float radius        = v_orb.forwardAndRadius.w;

    // Start on the sun's side of the whole character, whichever box face this fragment is on
    vec3 dir   = lightDirection(u_lightViewProj);
    Ray  ray   = Ray(v_worldPos - dir * radius * shape.boundsCentre.w * 2.5, dir);
    Ray  local = fancyLocalRay(ray, v_orb.centreAndSpeciesIdx.xyz, fancyBasis(v_orb), radius);

    FancyHit hit = intersectOrbFancy(local, shape);
    if (hit.type == FANCY_NONE) discard;

    vec4 clipPos = u_lightViewProj * vec4((ray.origin - u_cameraPos) + hit.t * ray.dir, 1.0);
    gl_FragDepth = (clipPos.z / clipPos.w) * 0.5 + 0.5;
}
