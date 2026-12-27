#version 410 core

#include "ubos/environment.glsl"
#include "ubos/camera.glsl"
#include "common/clouds.glsl"
#include "common/cloudMarch.glsl"

// Draws the clouds into a small image. RGB is their light, A the share of the sky that shows through

in vec2 v_ndc;
out vec4 fragColor;

uniform sampler2D u_gDepth;

// Whether any sky shows around this pixel, as far as sky.frag looks when it smooths this image
bool skyInView()
{
    vec2 pixel  = 1.0 / vec2(textureSize(u_gDepth, 0));
    vec2 middle = v_ndc * 0.5 + 0.5;
    for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
            vec4 depths = textureGather(u_gDepth, middle + vec2(x, y) * 2.0 * pixel);
            if (any(greaterThanEqual(depths, vec4(1.0)))) return true;
        }
    }
    return false;
}

void main()
{
    fragColor = vec4(0.0, 0.0, 0.0, 1.0);
    if (u_cloudCover <= 0.0 || !skyInView()) return;

    mat3  toWorld = mat3(u_cameraRight, u_cameraUp, -u_cameraForward);
    float f       = tan(u_fovY * 0.5);
    vec3  rayDir  = normalize(toWorld * vec3(v_ndc.x * f * aspectRatio, v_ndc.y * f, -1.0));

    int steps = int(mix(44.0, 24.0, clamp(rayDir.y * 2.0, 0.0, 1.0)));
    fragColor = marchClouds(rayDir, startOffset(ivec2(gl_FragCoord.xy)), steps);
}
