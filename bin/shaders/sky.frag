#version 410 core

#include "ubos/environment.glsl"
#include "ubos/atmosphere.glsl"
#include "ubos/camera.glsl"
#include "common/sky.glsl"

in vec2 v_ndc;
out vec4 fragColor;

uniform sampler2D u_cloudImage;

// The clouds are drawn small, with each pixel in a block of 4x4 sampled differently. This averages
// an area of exactly that size, so that no trace of the pattern is left. Each look-up blends four pixels
vec4 smoothClouds(vec2 uv)
{
    vec2 size  = vec2(textureSize(u_cloudImage, 0));
    vec2 at    = uv * size - 0.5;
    vec2 first = floor(at) - 1.0;
    vec2 part  = at - floor(at);

    // Along each axis, five pixels count for 1 - part, 1, 1, 1 and part
    vec3 weightX = vec3(2.0 - part.x, 2.0, part.x);
    vec3 weightY = vec3(2.0 - part.y, 2.0, part.y);
    vec3 pixelX  = (first.x + 0.5 + vec3(1.0 / weightX.x, 2.5, 4.0)) / size.x;
    vec3 pixelY  = (first.y + 0.5 + vec3(1.0 / weightY.x, 2.5, 4.0)) / size.y;

    vec4 sum = vec4(0.0);
    for (int y = 0; y < 3; ++y)
        for (int x = 0; x < 3; ++x)
            sum += weightX[x] * weightY[y] * texture(u_cloudImage, vec2(pixelX[x], pixelY[y]));
    return sum / 16.0;
}

void main() {
    mat3 worldToCamMatrix = mat3(u_cameraRight, u_cameraUp, -u_cameraForward);
    float f = tan(u_fovY * 0.5);
    vec3 rayDir = normalize(worldToCamMatrix * vec3(v_ndc.x * f * aspectRatio, v_ndc.y * f, -1.0));

    vec3 colour = evaluateSkyColor(rayDir, smoothClouds(v_ndc * 0.5 + 0.5), true);

    // A little noise hides the steps between the screen's shades of blue
    float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    fragColor   = vec4(colour + (noise - 0.5) / 255.0, 1.0);
}