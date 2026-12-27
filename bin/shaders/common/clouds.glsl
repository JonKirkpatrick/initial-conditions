#ifndef CLOUDS_GLSL
#define CLOUDS_GLSL

// Requires ubos/environment.glsl and ubos/camera.glsl to be included beforehand.
#include "common/skyColour.glsl"

const float CLOUD_BASE   = 1100.0; // metres above the sea
const float CLOUD_TOP    = 2300.0;
const float WEATHER_TILE = 16384.0; // metres after which the clouds repeat. Must match Clouds.h
const float SHAPE_TILE   = 2048.0;
const float FINE_TILE    = 512.0;
const float CLOUD_SHADOW_SPAN = 12288.0; // metres. Must match Clouds.h
const float LOWEST_SHADOW_SUN = 0.08;    // Height of the sun below which its shadows grow no longer
const float EXTINCTION   = 0.022;        // Light lost per metre in the thickest cloud

uniform sampler2D u_cloudWeather;   // From above. R: share of the map that is less cloudy, G: height
uniform sampler3D u_cloudShape;     // Billows: 1 in the middle of one, 0 between them
uniform sampler2D u_cloudShadowMap; // Share of sunlight that gets through

// ================== SHAPE ==================

// R: how far inside a cloud a place on the map is, 0 to 1. G: how tall its clouds grow
vec2 cloudsAbove(vec2 xz)
{
    const float SOFT_EDGE = 0.35;
    vec2 weather = textureLod(u_cloudWeather, (xz + u_cloudOffset) / WEATHER_TILE, 0.0).rg;
    float clear  = 1.0 - u_cloudCover * (1.0 + SOFT_EDGE);
    return vec2(clamp((weather.r - clear) / SOFT_EDGE, 0.0, 1.0), weather.g);
}

// Height is 0 at the bottom of the clouds and 1 at the top. Fine detail costs one more look-up
float cloudDensity(vec2 xz, float height, bool fine)
{
    vec2 above = cloudsAbove(xz);
    if (above.x <= 0.0 || height <= 0.0 || height >= 1.0) return 0.0;

    // Heaps with flat bottoms that taper towards their tops and edges, which merge into an even
    // layer as the sky fills up
    float layer = smoothstep(0.65, 1.0, u_cloudCover);
    float heap  = pow(above.x, 0.75) * mix(0.55, 1.0, above.y);
    float top   = mix(0.08 + 0.92 * heap, 0.50 + 0.25 * above.y, layer);
    float body  = smoothstep(0.0, 0.06, height) * (1.0 - height / top) * mix(sqrt(above.x), 1.0, 0.5 * layer);
    if (body <= 0.0) return 0.0;

    vec3  place   = vec3(xz + u_cloudOffset, height * (CLOUD_TOP - CLOUD_BASE) - u_cloudRise).xzy;
    float billows = textureLod(u_cloudShape, place / SHAPE_TILE, 0.0).r;
    if (fine) billows = mix(billows, textureLod(u_cloudShape, place / FINE_TILE, 0.0).r, 0.38);

    float gaps = mix(0.85, 0.55, layer);
    return clamp((body - (1.0 - billows) * gaps) * 3.0, 0.0, 1.0);
}

// ================== LIGHT ==================

struct CloudLight {
    vec3 direction; // towards the sun, or the moon at night
    vec3 direct;
    vec3 above;     // from the sky over the clouds
    vec3 below;     // from the ground and the sky under them
};

CloudLight currentCloudLight()
{
    vec3  sun       = normalize(u_sunDir);
    vec3  moon      = normalize(u_moonDir);
    float elevation = sunElevationDegrees(sun);

    CloudLight light;

    // The lower the sun, the more air its light has crossed. Clouds are high enough to catch
    // some of it for a while after sunset, from below
    vec3 colour = mix(vec3(0.85, 0.16, 0.20), vec3(1.05, 0.40, 0.18), smoothstep(-3.5, 0.5, elevation));
    colour = mix(colour, vec3(1.10, 0.72, 0.42), smoothstep(0.0, 6.0, elevation));
    colour = mix(colour, vec3(1.00, 0.97, 0.92), smoothstep(5.0, 18.0, elevation));
    vec3 sunlight = colour * smoothstep(-6.5, -0.5, elevation) * u_daylight;

    // An unbroken layer hides most of a sunset
    sunlight *= 1.0 - 0.65 * smoothstep(0.75, 1.0, u_cloudCover) * (1.0 - smoothstep(2.0, 15.0, elevation));

    // A full moon shows their edges at night
    float moonFullness = 0.5 - 0.5 * dot(sun, moon);
    vec3  moonlight    = vec3(0.075, 0.085, 0.11) * moonFullness * moonFullness
                       * smoothstep(0.0, 0.15, moon.y) * (1.0 - smoothstep(-10.0, -6.5, elevation));

    light.direction = elevation > -6.5 ? sun : moon;
    light.direct    = elevation > -6.5 ? sunlight : moonlight;

    SkyLight sky = currentSkyLight(elevation);
    vec3 zenith  = clearSkyColour(0.8, sky);
    vec3 horizon = clearSkyColour(0.0, sky);
    float grey   = dot(zenith, vec3(0.3, 0.5, 0.2));
    light.above  = mix(vec3(grey), zenith, 0.55) * 0.95;
    light.below  = mix(horizon, vec3(dot(horizon, vec3(0.3, 0.5, 0.2))), 0.45) * mix(0.62, 0.56, u_cloudCover);
    return light;
}

// Clouds too far away to tell apart, as colour and share of the sky that shows through. They only
// close the sky when it is nearly overcast
vec4 distantClouds(CloudLight light)
{
    float cover = smoothstep(0.45, 0.95, u_cloudCover);
    vec3 colour = light.below * 1.15 + light.above * 0.10 + light.direct * 0.10;
    return vec4(colour * cover, 1.0 - cover);
}

// ================== SHADOWS ==================

// Where a line towards the sun through a point meets sea level
vec2 alongSunToSeaLevel(vec3 worldPos, vec3 sunDir)
{
    return worldPos.xz - sunDir.xz / max(sunDir.y, LOWEST_SHADOW_SUN) * worldPos.y;
}

// Share of sunlight that the clouds let through to a point below them
float cloudShadow(vec3 worldPos, vec3 sunDir)
{
    vec2  uv     = (alongSunToSeaLevel(worldPos, sunDir) - u_cloudShadowCentre) / CLOUD_SHADOW_SPAN + 0.5;
    vec2  inside = smoothstep(vec2(0.0), vec2(0.06), uv) * smoothstep(vec2(0.0), vec2(0.06), 1.0 - uv);
    float light  = textureLod(u_cloudShadowMap, uv, 0.0).r;
    return mix(1.0 - 0.8 * u_cloudCover, light, inside.x * inside.y);
}

// Light that reaches the ground from the clouds themselves, which replaces some of the lost sunlight
vec3 cloudAmbient()
{
    return vec3(0.38, 0.40, 0.43) * pow(u_cloudCover, 1.5);
}

// Haze is lit by the sky, so it turns grey with it
vec3 cloudyFog(vec3 fogColour)
{
    vec3 grey = vec3(dot(fogColour, vec3(0.3, 0.5, 0.2))) * vec3(0.72, 0.75, 0.79);
    return mix(fogColour, grey, smoothstep(0.45, 1.0, u_cloudCover) * 0.85);
}

#endif // CLOUDS_GLSL
