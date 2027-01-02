#version 410 core

uniform mat4 u_previewViewProj;

layout(location = X) in vec3 a_position;
layout(location = X) in vec3 a_normal;
layout(location = X) in uint a_material;

out vec3 v_place;
out vec3 v_normal;
flat out uint v_material;

void main()
{
    v_place     = a_position;
    v_normal    = a_normal;
    v_material  = a_material;
    gl_Position = u_previewViewProj * vec4(a_position, 1.0);
}
