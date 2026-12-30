#version 410 core

// The surface of lakes and rivers. ocean.frag colours it, like the sea

#include "ubos/camera.glsl"

layout(location = X) in vec3 a_place; // In the world
layout(location = X) in vec2 a_rise;  // Metres it rises per metre along x and z

out vec3 FragPos;
out vec2 v_restXZ;
out vec3 v_still;

void main()
{
    FragPos     = a_place;
    v_restXZ    = a_place.xz;
    v_still     = vec3(a_rise, a_place.y);
    gl_Position = worldToClip(a_place);
}
