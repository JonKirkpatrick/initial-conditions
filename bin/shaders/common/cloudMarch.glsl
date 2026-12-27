#ifndef CLOUD_MARCH_GLSL
#define CLOUD_MARCH_GLSL

// Requires common/clouds.glsl to be included beforehand.

const float FURTHEST = 40000.0; // metres

// Distance to where a ray reaches an altitude, with the Earth curving away below it
float distanceToAltitude(vec3 rayDir, float altitude)
{
    const float EARTH_RADIUS = 6371000.0;
    float climb = altitude - u_cameraPos.y;
    float curve = 4.0 * climb * (1.0 - rayDir.y * rayDir.y) / (2.0 * EARTH_RADIUS);
    return climb <= 0.0 ? 0.0 : 2.0 * climb / (rayDir.y + sqrt(rayDir.y * rayDir.y + curve));
}

// Light scatters mostly onwards, which gives clouds in front of the sun a bright rim
float scatter(float cosine, float g)
{
    return (1.0 - g * g) / pow(1.0 + g * g - 2.0 * g * cosine, 1.5);
}

// Share of direct light that reaches a point and leaves it towards the viewer
float directLight(vec2 xz, float height, vec3 direction, float cosine)
{
    const float DEPTH = CLOUD_TOP - CLOUD_BASE;
    float thickness = 0.0, reached = 0.0, stride = 45.0;
    for (int i = 0; i < 4; ++i) {
        float at = reached + stride * 0.5;
        thickness += cloudDensity(xz + direction.xz * at, height + direction.y * at / DEPTH, false) * stride;
        reached   += stride;
        stride    *= 1.9;
    }
    thickness *= EXTINCTION * 0.5; // Clouds scatter far more light than they stop

    // Light that bounced about inside gets further, but loses its direction
    float once = exp(-thickness)        * mix(scatter(cosine, 0.65), scatter(cosine, -0.2), 0.5);
    float more = exp(-thickness * 0.35) * mix(1.0, scatter(cosine, 0.3), 0.5);
    float lots = exp(-thickness * 0.10);
    return min(once, 3.0) * 0.34 + more * 0.34 + lots * 0.20;
}

// Neighbouring pixels start at different points, for the caller to blend back together
float startOffset(ivec2 pixel)
{
    const float ORDER[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0, 3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);
    ivec2 cell = pixel & 3;
    return (ORDER[cell.y * 4 + cell.x] + 0.5) / 16.0;
}

// The clouds along a ray from the camera: RGB is their light, A the share of the sky that shows through
vec4 marchClouds(vec3 rayDir, float start, int steps)
{
    if (u_cloudCover <= 0.0) return vec4(0.0, 0.0, 0.0, 1.0);

    CloudLight light = currentCloudLight();
    vec4 distant     = distantClouds(light);
    if (rayDir.y < -0.02) return distant;

    float from   = distanceToAltitude(rayDir, CLOUD_BASE);
    float to     = min(distanceToAltitude(rayDir, CLOUD_TOP), FURTHEST);
    float nearby = 1.0 - smoothstep(FURTHEST * 0.35, FURTHEST * 0.9, from);
    if (from >= to || nearby <= 0.0) return distant;

    float stride = (to - from) / float(steps);
    float cosine = dot(rayDir, light.direction);

    vec3  colour  = vec3(0.0);
    float through = 1.0;
    float middle  = 0.0, weight = 0.0; // Average distance of what is seen
    for (int i = 0; i < steps && through > 0.02; ++i) {
        float along    = from + (float(i) + start) * stride;
        vec2  xz       = u_cameraPos.xz + rayDir.xz * along;
        float altitude = u_cameraPos.y + rayDir.y * along + along * along * (1.0 - rayDir.y * rayDir.y) / 12742000.0;
        float height   = (altitude - CLOUD_BASE) / (CLOUD_TOP - CLOUD_BASE);

        float density = cloudDensity(xz, height, along < 12000.0);
        if (density <= 0.0) continue;

        vec3  lit    = light.direct * directLight(xz, height, light.direction, cosine)
                     + mix(light.below, light.above, clamp(height * 1.3, 0.0, 1.0)) * mix(1.0, 0.75, density);
        float passed = exp(-density * EXTINCTION * stride);
        float seen   = through * (1.0 - passed);
        colour  += lit * seen;
        middle  += along * seen;
        weight  += seen;
        through *= passed;
    }

    // What is far off fades into the haze
    float clear = weight > 0.0 ? nearby * exp(-middle / weight / 30000.0) : nearby;
    return mix(distant, vec4(colour, through), clear);
}

#endif // CLOUD_MARCH_GLSL
