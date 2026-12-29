#version 410 core

#include "ubos/camera.glsl"
#include "ubos/environment.glsl"
#include "common/meshInstance.glsl"

layout(location = X) in vec3 a_position;

uniform mat4 u_lightViewProj;

void main()
{
    vec3 offset = instanceOffset(a_position), normal = vec3(0.0, 1.0, 0.0);
    blowInWind(offset, normal);
    vec3 fromCamera = (a_instancePosScale.xyz - u_cameraPos) + offset;
    gl_Position = u_lightViewProj * vec4(fromCamera, 1.0);
}
