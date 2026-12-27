// Camera::getProjectionMatrix maps near..far to an NDC z of 0..1. OpenGL still applies its own
// z * 0.5 + 0.5 afterwards, so depth buffer values run from 0.5 at the near plane to 1.0 at the
// far plane. The next two functions are the only places that need to know this.

// Depth buffer value to distance along the camera's forward axis
float linearizeDepth(float d, float nearZ, float farZ)
{
    float ndc = d * 2.0 - 1.0;
    return (nearZ * farZ) / (farZ - ndc * (farZ - nearZ));
}

// Distance along the camera's forward axis to depth buffer value, for ray cast surfaces.
// Projecting an absolute world position instead loses precision far from the world origin,
// which SSAO then picks up as rings on smooth surfaces.
float depthFromViewDistance(float viewDistance, mat4 proj)
{
    float ndc = (proj[3][2] - proj[2][2] * viewDistance) / viewDistance;
    return ndc * 0.5 + 0.5;
}

vec3 reconstructWorldPos(vec2 uv, float rawDepth, mat4 invViewProj) {
    vec4 ndc = vec4(
        uv.x * 2.0 - 1.0,
        uv.y * 2.0 - 1.0,
        rawDepth * 2.0 - 1.0,
        1.0
    );
    vec4 worldPosPadded = invViewProj * ndc;
    return worldPosPadded.xyz / worldPosPadded.w;
}

float schlickFresnel(float f0, float cosTheta)
{
    float clampedCos = clamp(cosTheta, 0.0, 1.0);
    float x = 1.0 - clampedCos;
    float x2 = x * x;
    return f0 + (1.0 - f0) * (x2 * x2 * x);
}

vec3 schlickFresnel(vec3 f0, float cosTheta)
{
    float clampedCos = clamp(cosTheta, 0.0, 1.0);
    float x = 1.0 - clampedCos;
    float x2 = x * x;
    return f0 + (1.0 - f0) * (x2 * x2 * x);
}