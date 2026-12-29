#version 410 core

#include "ubos/camera.glsl"
#include "ubos/environment.glsl"
#include "common/meshInstance.glsl"

layout(location = X) in vec3 a_position;
layout(location = X) in vec3 a_normal;

out vec3 v_normal;
out vec3 v_fromCamera;

void main()
{
    // As in mesh.vert
    v_fromCamera = (a_instancePosScale.xyz - u_cameraPos) + instanceOffset(a_position);
    v_normal     = instanceNormal(a_normal);
    gl_Position  = u_proj * vec4(mat3(u_view) * v_fromCamera, 1.0);
}
