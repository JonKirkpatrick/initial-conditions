#ifndef WATER_GLSL
#define WATER_GLSL

// Requires ubos/environment.glsl to be included beforehand.

// ================== WAVES ==================
// The mesh of the sea is far too coarse to show these, so ocean.frag works out their slopes for
// each pixel

const int WAVES = 5;

struct Wave { vec2 direction; float steepness; float waveLength; };

vec2 turned(vec2 v, float angle)
{
    float s = sin(angle);
    float c = cos(angle);
    return vec2(v.x * c - v.y * s, v.x * s + v.y * c);
}

vec2 windHeading()
{
    return length(u_windDirection) > 0.001 ? normalize(u_windDirection) : vec2(1.0, 0.0);
}

Wave seaWave(int i)
{
    vec2 wind = windHeading();

    // Low wind makes long calm swells, high wind steep and sharp waves
    float windFactor  = clamp(u_windSpeed / 10.0, 0.1, 2.5);
    float swellFactor = clamp(u_windSpeed / 15.0, 0.3, 1.8);

    if (i == 0) return Wave(turned(wind,  0.1), 0.12 * swellFactor, 45.0);
    if (i == 1) return Wave(turned(wind, -0.2), 0.08 * swellFactor, 25.0);
    if (i == 2) return Wave(wind,               0.15 * windFactor,  12.0);
    if (i == 3) return Wave(turned(wind,  0.4), 0.18 * windFactor,   4.0);
    return             Wave(turned(wind, -0.5), 0.15 * windFactor,   1.8);
}

// Radians along a wave at a place and time
float wavePhase(Wave wave, vec2 xz, float time)
{
    float k     = 2.0 * 3.14159265 / wave.waveLength;
    float speed = sqrt(9.81 / k); // Set by gravity: long waves are faster
    return k * (dot(wave.direction, xz) - speed * time * 0.5);
}

// ================== REFLECTED SKY ==================
// The whole sky above the camera in one round picture, straight up in the middle and the horizon
// around the edge

const float SKY_MAP_REACH = 1.1; // The horizon lies this much inside the edge

vec3 skyMapDirection(vec2 ndc)
{
    vec2  p = ndc * SKY_MAP_REACH;
    float r = dot(p, p);
    // Outside the horizon the sky is mirrored, so that blurring the map brings in nothing dark
    return vec3(2.0 * p.x, abs(1.0 - r), 2.0 * p.y) / (1.0 + r);
}

vec2 skyMapPlace(vec3 direction)
{
    return direction.xz / (1.0 + direction.y) / SKY_MAP_REACH * 0.5 + 0.5;
}

#endif // WATER_GLSL
