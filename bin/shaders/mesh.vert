#version 410 core

#include "ubos/camera.glsl"
#include "ubos/environment.glsl"
#include "common/meshInstance.glsl"

layout(location = X) in vec3 a_position;
layout(location = X) in vec3 a_normal;
layout(location = X) in uint a_material;

out vec3 v_normal;
flat out uint v_material;

void main()
{
    // World coordinates are large, so subtract the camera first to keep precision
    vec3 offset = instanceOffset(a_position);
    vec3 normal = instanceNormal(a_normal);
    blowInWind(offset, normal);
    vec3 fromCamera = (a_instancePosScale.xyz - u_cameraPos) + offset;

    v_normal    = normal;
    v_material  = a_material;
    gl_Position = u_proj * vec4(mat3(u_view) * fromCamera, 1.0);
}
