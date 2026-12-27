// Camera::getProjectionMatrix maps near..far to an NDC z of 0..1. OpenGL still applies its own
// z * 0.5 + 0.5 afterwards, so depth buffer values run from 0.5 at the near plane to 1.0 at the
// far plane. The next two functions are the only places that need to know this.

// Depth buffer value to distance along the camera's forward axis
float linearizeDepth(float d, float nearZ, float farZ)
{
    // Far away d is close to 1, so start from the difference, which is exact
    return (nearZ * farZ) / (nearZ + 2.0 * (1.0 - d) * (farZ - nearZ));
}

// Distance along the camera's forward axis to depth buffer value, for ray cast surfaces.
// Projecting an absolute world position instead loses precision far from the world origin,
// which SSAO then picks up as rings on smooth surfaces.
float depthFromViewDistance(float viewDistance, mat4 proj)
{
    float ndc = (proj[3][2] - proj[2][2] * viewDistance) / viewDistance;
    return ndc * 0.5 + 0.5;
}

// Position of a pixel relative to the camera, in world directions
vec3 fromCameraToPixel(vec2 uv, float viewDistance, mat4 proj, mat4 view)
{
    vec2 across = (uv * 2.0 - 1.0) / vec2(proj[0][0], proj[1][1]);
    return vec3(across, -1.0) * viewDistance * mat3(view); // On this side, a matrix turns back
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