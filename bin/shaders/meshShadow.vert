#version 410 core

#include "ubos/camera.glsl"
#include "common/meshInstance.glsl"

layout(location = X) in vec3 a_position;

uniform mat4 u_lightViewProj;

void main()
{
    vec3 fromCamera = (a_instancePosScale.xyz - u_cameraPos) + instanceOffset(a_position);
    gl_Position = u_lightViewProj * vec4(fromCamera, 1.0);
}
