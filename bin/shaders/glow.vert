#version 410 core

#include "ubos/camera.glsl"

layout(location = X) in vec4 a_place;  // w = radius
layout(location = X) in vec4 a_along;  // From the middle of a flame to its tip. w = how far it has burnt out, below 0 for a round speck
layout(location = X) in vec4 a_colour; // w = how much it hides, below 0 for only a haze

out vec2      v_across; // -1 to 1, with the tip of a flame up
out vec3      FragPos;
flat out vec4 v_colour;
flat out vec2 v_burnt;  // x as in a_along, y differs from one to the next

void main()
{
    vec3  toCamera = u_cameraPos - a_place.xyz;
    float away     = length(toCamera);
    vec3  view     = toCamera / away;
    v_across       = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0;
    v_colour       = a_colour;
    v_burnt        = vec2(a_along.w, fract(float(gl_InstanceID) * 0.618034));

    vec3 right = u_cameraRight, up = u_cameraUp;
    float size = a_place.w;
    if (a_along.w < 0.0) {
        // Never smaller than a few pixels, or it would twinkle as it moves. It gets fainter instead
        const float SMALLEST = 4.0;
        float least = SMALLEST * 2.0 * away * tan(u_fovY * 0.5) / u_viewportSize.y;
        if (size < least) {
            v_colour.rgb *= size / least;
            size = least;
        }
        v_colour.rgb *= smoothstep(0.4, 1.2, away); // Not into the player's eyes
        up *= size;
    } else {
        // From above, flames are as wide as they are long
        vec3  along = a_along.xyz - view * dot(a_along.xyz, view);
        float seen  = length(along);
        if (seen > 0.001) {
            right = normalize(cross(along, view));
            up    = along / seen * max(seen, size);
        } else up *= size;
    }

    FragPos     = a_place.xyz + right * v_across.x * size + up * v_across.y;
    gl_Position = worldToClip(FragPos);
}
