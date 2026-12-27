// ==============================================================================
// == meshInstance.glsl =========================================================
// == Per-instance placement for the mesh passes. Vertex shaders only.          ==
// == Must match ModelInstance in Model.h.                                      ==
// ==============================================================================
#ifndef MESH_INSTANCE_GLSL
#define MESH_INSTANCE_GLSL

layout(location = X) in vec4 a_instancePosScale;
layout(location = X) in vec4 a_instanceRotation;

vec3 rotateByInstance(vec3 v)
{
    vec4 q = a_instanceRotation;
    return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v);
}

// Offset of a vertex from the instance's origin, in world axes
vec3 instanceOffset(vec3 position)
{
    return rotateByInstance(position * a_instancePosScale.w);
}

#endif // MESH_INSTANCE_GLSL
