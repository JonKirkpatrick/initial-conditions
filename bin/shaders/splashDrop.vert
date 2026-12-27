#version 410 core

#include "ubos/camera.glsl"

layout(location = X) in vec4 a_drop;   // xyz = place, w = radius
layout(location = X) in vec4 a_motion; // xyz = velocity

out vec2 v_across; // -1 to 1
out vec3 FragPos;

void main()
{
    // Smeared along the way it goes, as seen from the camera
    vec3  view    = normalize(a_drop.xyz - u_cameraPos);
    vec3  motion  = a_motion.xyz - view * dot(a_motion.xyz, view);
    float speed   = length(motion);
    vec3  along   = speed > 0.05 ? motion / speed : u_cameraUp;
    vec3  sideways = normalize(cross(along, view));

    v_across    = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0;
    FragPos     = a_drop.xyz + sideways * v_across.x * a_drop.w
                + along * v_across.y * (a_drop.w + speed * 0.012);
    gl_Position = u_viewProj * vec4(FragPos, 1.0);
}
