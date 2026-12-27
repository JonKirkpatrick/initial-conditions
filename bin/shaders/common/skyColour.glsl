#ifndef SKY_COLOUR_GLSL
#define SKY_COLOUR_GLSL

#include "common/celestial.glsl"

// How much of each kind of sky there is right now
struct SkyLight { float day, twilight, night, eclipse; };

SkyLight currentSkyLight(float sunElevation)
{
    DayNightFactors f = computeDayNightFactors(sunElevation);
    SkyLight light;
    light.day      = f.day * u_daylight;
    light.night    = f.night;
    light.twilight = f.twilight * mix(0.35, 1.0, u_daylight);
    light.eclipse  = f.day * (1.0 - u_daylight);
    return light;
}

// The empty sky, by how far up the view points: -1 is straight down, 1 straight up
vec3 clearSkyColour(float height, SkyLight light)
{
    vec3 dayZenith       = vec3(0.18, 0.42, 0.92);
    vec3 dayHorizon      = vec3(0.68, 0.78, 0.95);
    vec3 twilightZenith  = vec3(0.38, 0.22, 0.55);
    vec3 twilightHorizon = vec3(0.92, 0.48, 0.32);
    vec3 nightZenith     = vec3(0.008, 0.006, 0.035);
    vec3 nightHorizon    = vec3(0.025, 0.018, 0.055);

    float t = pow(clamp((height + 1.0) * 0.5, 0.0, 1.0), 1.35);

    vec3 colour = mix(dayHorizon, dayZenith, t) * light.day
                + mix(twilightHorizon, twilightZenith, t) * light.twilight
                + mix(nightHorizon, nightZenith, t) * light.night;

    // In the moon's shadow the sky overhead goes dark, while daylight from beyond it still shows
    // all around the horizon
    vec3 shadowZenith  = vec3(0.035, 0.050, 0.120);
    vec3 shadowHorizon = vec3(0.62, 0.36, 0.20);
    colour += mix(shadowZenith, shadowHorizon, pow(1.0 - clamp(height, 0.0, 1.0), 7.0)) * light.eclipse;
    return colour;
}

#endif // SKY_COLOUR_GLSL
