// ==============================================================================
// == meshInstance.glsl =========================================================
// == Per-instance placement for the mesh passes. Vertex shaders only.          ==
// == Must match ModelInstance in Model.h. Needs ubos/environment.glsl.         ==
// ==============================================================================
#ifndef MESH_INSTANCE_GLSL
#define MESH_INSTANCE_GLSL

layout(location = X) in vec4 a_instancePosScale;
layout(location = X) in vec4 a_instanceRotation;
layout(location = X) in vec4 a_instanceStretchRise; // x = scale along X, y = rise per metre of X, z = how far the wind bends it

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

// 0 in a lull and 1 in a gust. Repeats every 512 m, as Gusts::REPEAT in Plants.h
float gustAt(vec2 xz)
{
    const float WAVE = 6.28318531 / 512.0;
    vec2  p = mod(xz, 512.0) - u_gustOffset;
    float a = sin(WAVE * dot(p, vec2(17.0, 9.0)) + 1.6 * sin(WAVE * dot(p, vec2(-5.0, 11.0))));
    float b = sin(WAVE * dot(p, vec2(-13.0, 31.0)) + 1.3 * sin(WAVE * dot(p, vec2(12.0, 7.0))));
    return smoothstep(-1.4, 1.5, a + 0.6 * b);
}

// Bends a plant with the wind, more towards its top, without making it longer. Both are from its origin, in world axes
void blowInWind(inout vec3 offset, inout vec3 normal)
{
    float bends = a_instanceStretchRise.z;
    if (bends <= 0.0 || offset.y <= 0.0) return;

    const float MOST = 1.15; // Radians
    vec2  place   = a_instancePosScale.xz + offset.xz;
    float gust    = gustAt(place);
    float own     = fract(sin(dot(mod(a_instancePosScale.xz, 97.0), vec2(12.99, 78.23))) * 43758.5) * 6.2832;
    float tremble = sin(u_windFlutter * 3.0 + own + 5.0 * offset.x) + 0.6 * sin(u_windFlutter * 5.0 + 1.7 * own + 6.0 * offset.z);
    float lean    = bends * u_windSpeed * offset.y * (0.25 + 0.85 * gust + 0.07 * tremble);
    lean = MOST * (1.0 - exp(-max(lean, 0.0) / MOST));

    vec3  along = vec3(u_windDirection.x, 0.0, u_windDirection.y);
    float c = cos(lean), s = sin(lean);
    offset  = vec3(offset.x, 0.0, offset.z) + offset.y * (s * along + vec3(0.0, c, 0.0));
    float forward = dot(normal, along);
    normal += along * (forward * (c - 1.0) + normal.y * s) + vec3(0.0, normal.y * (c - 1.0) - forward * s, 0.0);
}

#endif // MESH_INSTANCE_GLSL
