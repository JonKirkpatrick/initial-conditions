// ==============================================================================
// == meshInstance.glsl =========================================================
// == Per-instance placement for the mesh passes. Vertex shaders only.          ==
// == Must match ModelInstance in Model.h.                                      ==
// ==============================================================================
#ifndef MESH_INSTANCE_GLSL
#define MESH_INSTANCE_GLSL

layout(location = X) in vec4 a_instancePosScale;
layout(location = X) in vec4 a_instanceRotation;
layout(location = X) in vec4 a_instanceStretchRise; // x = scale along X, y = rise per metre of X

vec3 rotateByInstance(vec3 v)
{
    vec4 q = a_instanceRotation;
    return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v);
}

// Offset of a vertex from the instance's origin, in world axes
vec3 instanceOffset(vec3 position)
{
    vec3 shaped = vec3(position.x * a_instanceStretchRise.x,
                       position.y + position.x * a_instanceStretchRise.y,
                       position.z);
    return rotateByInstance(shaped * a_instancePosScale.w);
}

// World direction of a normal, which stretching and slanting turn
vec3 instanceNormal(vec3 normal)
{
    normal.x = (normal.x - normal.y * a_instanceStretchRise.y) / a_instanceStretchRise.x;
    return rotateByInstance(normalize(normal));
}

#endif // MESH_INSTANCE_GLSL
