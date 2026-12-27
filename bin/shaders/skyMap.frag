#version 410 core

#include "ubos/environment.glsl"
#include "ubos/camera.glsl"
#include "ubos/atmosphere.glsl"
#include "common/clouds.glsl"
#include "common/cloudMarch.glsl"
#include "common/sky.glsl"
#include "common/water.glsl"

// Draws the sky for the sea to reflect. The sun and moon are too small for this picture, so
// ocean.frag adds their glitter. A is the share of the sky that shows through the clouds

in vec2 v_ndc;
out vec4 fragColor;

void main()
{
    vec3 rayDir = skyMapDirection(v_ndc);
    vec4 clouds = marchClouds(rayDir, startOffset(ivec2(gl_FragCoord.xy)), 16);
    fragColor   = vec4(evaluateSkyColor(rayDir, clouds, false), clouds.a);
}
