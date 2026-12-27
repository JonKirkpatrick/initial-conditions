#version 410 core

#include "ubos/environment.glsl"
#include "ubos/camera.glsl"
#include "common/clouds.glsl"

// Draws the clouds' shadow: the share of sunlight that crosses them on its way to each point at sea level

in vec2 v_ndc;
out float outLight;

void main()
{
    const int   STEPS = 8;
    const float DEPTH = CLOUD_TOP - CLOUD_BASE;

    vec3  sunDir = normalize(u_sunDir);
    float climb  = max(sunDir.y, LOWEST_SHADOW_SUN);
    vec2  ground = u_cloudShadowCentre + v_ndc * 0.5 * CLOUD_SHADOW_SPAN;

    float thickness = 0.0;
    for (int i = 0; i < STEPS; ++i) {
        float height = (float(i) + 0.5) / float(STEPS);
        vec2  xz     = ground + sunDir.xz / climb * (CLOUD_BASE + height * DEPTH);
        thickness   += cloudDensity(xz, height, false);
    }
    thickness *= EXTINCTION * DEPTH / float(STEPS) / max(climb, 0.35);

    // Much of the light still gets through thin cloud, scattered
    outLight = mix(exp(-thickness * 0.55), 1.0, 0.04);
}
