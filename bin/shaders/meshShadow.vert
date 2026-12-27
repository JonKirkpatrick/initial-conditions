#version 410 core

#include "common/meshInstance.glsl"

layout(location = X) in vec3 a_position;

uniform mat4 u_lightViewProj;

void main()
{
    gl_Position = u_lightViewProj * vec4(a_instancePosScale.xyz + instanceOffset(a_position), 1.0);
}
