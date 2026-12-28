#version 410 core
#include "ubos/camera.glsl"
#include "common/gBuffer.glsl"
#include "common/optics.glsl"

out float FragColor;

// ==============================================================================
// == Texture Samplers ==========================================================
// ==============================================================================
uniform sampler2D u_ssaoInput; // Half size: openness, distance

// Smooths the half-size image and brings it to full size, without crossing the edges of things
void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    float depth = texelFetch(u_gDepth, pixel, 0).r;
    if (depth == 1.0) { // Sky
        FragColor = 1.0;
        return;
    }
    float ahead  = linearizeDepth(depth, u_nearPlane, u_farPlane);
    vec3  normal = mat3(u_view) * normalize(texelFetch(u_gNormal, pixel, 0).xyz);

    // From a position in the picture to a direction, as far as 1 m ahead
    vec2 fullSize = vec2(textureSize(u_gDepth, 0));
    vec2 toRay    = 2.0 / (fullSize * vec2(u_proj[0][0], u_proj[1][1]));
    vec2 fromEdge = -1.0 / vec2(u_proj[0][0], u_proj[1][1]);
    vec3 position = vec3((vec2(pixel) + 0.5) * toRay + fromEdge, -1.0) * ahead;

    // How far a neighbour may lie from the plane of this surface. Grows with the size of a pixel.
    float tolerance = max(0.05, ahead * 0.01);

    // The noise repeats every 4 pixels of the half-size image, so a square exactly 4 wide evens it
    // out. It covers 5 pixels, of which the outer ones only partly.
    vec2  centre = vec2(pixel) * 0.5; // Each half-size pixel saw the first of its 2x2
    ivec2 middle = ivec2(floor(centre));
    vec2  within = centre - vec2(middle);
    ivec2 last   = textureSize(u_ssaoInput, 0) - 1;

    float sum = 0.0, total = 0.0;
    for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
            ivec2 at        = clamp(middle + ivec2(x, y), ivec2(0), last);
            vec2  neighbour = texelFetch(u_ssaoInput, at, 0).rg;

            vec2  covered = clamp(2.5 - abs(vec2(x, y) - within), 0.0, 1.0);
            vec3  there   = vec3((vec2(at * 2) + 0.5) * toRay + fromEdge, -1.0) * neighbour.g;
            float away    = dot(there - position, normal) / tolerance;
            float weight  = covered.x * covered.y * exp(-0.5 * away * away) + 1e-6;

            sum   += neighbour.r * weight;
            total += weight;
        }
    }
    FragColor = sum / total;
}
