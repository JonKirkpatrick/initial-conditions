#ifndef COMMON_SKY_GLSL
#define COMMON_SKY_GLSL

#include "common/celestial.glsl"
#include "common/fog.glsl"

uniform samplerCube u_skyCubemap;
uniform mat3        u_starRotationMatrix;
uniform bool        u_useSkyCubemap;
uniform sampler2D   u_moonTexture;

// The moon's disc as seen along a ray
struct MoonView {
    float cover;   // 1 on the disc, 0 off it
    vec2  pos;     // from its middle, in moon radii: x to the right, y towards its north
    vec2  uv;
    vec3  toRight; // the directions that x and y stand for
    vec3  toNorth;
};

MoonView viewMoon(vec3 rayDir, vec3 moonDir)
{
    MoonView moon;
    moon.toRight = normalize(cross(moonDir, u_moonNorth));
    moon.toNorth = cross(moon.toRight, moonDir);
    moon.pos     = vec2(dot(rayDir, moon.toRight), dot(rayDir, moon.toNorth)) / sin(MOON_ANGULAR_RADIUS);

    // The photograph fades out a little before the edge of the image
    const float IMAGE_RADIUS = 0.485;
    moon.uv = vec2(0.5) + vec2(moon.pos.x, -moon.pos.y) * IMAGE_RADIUS;

    float edge = clamp(fwidth(length(moon.pos)), 0.001, 0.2);
    moon.cover = dot(rayDir, moonDir) > 0.0 ? 1.0 - smoothstep(1.0 - edge, 1.0 + edge, length(moon.pos)) : 0.0;
    return moon;
}

// Light that reaches a point on the moon through Earth's shadow: white outside it, deep red inside,
// where only light bent through the air around the Earth still arrives
vec3 lightThroughEarthShadow(MoonView moon)
{
    vec2  middle   = vec2(dot(u_earthShadow, moon.toRight), dot(u_earthShadow, moon.toNorth));
    float fromAxis = distance(moon.pos, middle);
    if (dot(u_earthShadow, u_earthShadow) > 100.0) return vec3(1.0);

    float outside = smoothstep(u_umbraRadius - 0.04, u_penumbraRadius, fromAxis);
    float depth   = clamp(1.0 - fromAxis / u_umbraRadius, 0.0, 1.0);
    vec3  copper  = mix(vec3(0.62, 0.24, 0.12), vec3(0.26, 0.055, 0.025), smoothstep(0.0, 0.75, depth));
    return mix(copper, vec3(1.0), pow(outside, 0.8));
}

// The moonlight that arrives here, to be laid over the sky in front of the moon
vec3 moonlight(MoonView moon, vec3 albedo, vec3 moonDir, vec3 sunDir, float skyBrightness)
{
    float height   = sqrt(max(1.0 - dot(moon.pos, moon.pos), 0.0)); // of the ball, towards the viewer
    vec3  normal   = moon.toRight * moon.pos.x + moon.toNorth * moon.pos.y - moonDir * height;
    float sunlight = max(dot(normal, sunDir), 0.0);

    // At night a soft ball. In a bright sky only its dust shows, which is lit almost evenly
    // right up to the edge
    float limb  = mix(0.4, 1.0, height);
    float soft  = 0.95 * sunlight * limb;
    float dusty = 2.2 * sunlight / (sunlight + height + 0.08);
    vec3  lit   = albedo * mix(soft, dusty, skyBrightness) * lightThroughEarthShadow(moon);

    // Sunlight that the Earth sends back onto the dark side
    vec3 earthshine = (albedo * 0.05 + vec3(0.009, 0.015, 0.024) * (1.0 - sunlight)) * limb;
    return lit + earthshine * (1.0 - skyBrightness);
}

// The sun's outer air, which only shows while the moon covers all of its disc
vec3 corona(vec3 rayDir, vec3 sunDir, float sunRadius)
{
    float fromSun = acos(clamp(dot(rayDir, sunDir), -1.0, 1.0)) / sunRadius;
    if (fromSun > 9.0 || fromSun < 0.5) return vec3(0.0);

    vec3  across = normalize(cross(sunDir, u_moonNorth));
    vec3  north  = cross(across, sunDir);
    vec2  way    = normalize(vec2(dot(rayDir, across), dot(rayDir, north)) + 1e-6);
    float angle  = atan(way.y, way.x);

    // Long streamers near its equator and short plumes at its poles
    float streamers = 0.55 + 0.45 * way.x * way.x
                    + 0.16 * sin(angle * 5.0 + 0.7) + 0.10 * sin(angle * 11.0 + 2.1)
                    + 0.05 * sin(angle * 31.0 + fromSun * 0.8);
    float reach = max(fromSun, 1.0);
    float glow  = 0.95 * pow(reach, -6.0) + 0.55 * streamers * pow(reach, -2.6);
    glow *= 1.0 - smoothstep(5.0, 9.0, fromSun);

    float rim = exp(-abs(fromSun - 1.0) * 60.0) * (0.5 + 0.5 * sin(angle * 7.0 + 1.0));
    return glow * vec3(0.93, 0.96, 1.0) + rim * vec3(1.0, 0.25, 0.35) * 0.6;
}

vec3 evaluateSkyColor(vec3 rayDir)
{
    float height       = rayDir.y;
    vec3  sunDirNorm   = normalize(u_sunDir);
    vec3  moonDirNorm  = normalize(u_moonDir);
    float sunDot       = max(dot(rayDir, sunDirNorm), 0.0);
    float sunElevation = sunElevationDegrees(sunDirNorm);

    // ================== BLEND FACTORS ==================
    DayNightFactors f    = computeDayNightFactors(sunElevation);
    float dayFactor      = f.day * u_daylight;
    float nightFactor    = f.night;
    float twilightFactor = f.twilight * mix(0.35, 1.0, u_daylight);
    float eclipseFactor  = f.day * (1.0 - u_daylight);

    // ================== SKY COLORS ==================
    vec3 dayZenith       = vec3(0.18, 0.42, 0.92);
    vec3 dayHorizon      = vec3(0.68, 0.78, 0.95);
    vec3 twilightZenith  = vec3(0.38, 0.22, 0.55);
    vec3 twilightHorizon = vec3(0.92, 0.48, 0.32);
    vec3 nightZenith     = vec3(0.008, 0.006, 0.035);
    vec3 nightHorizon    = vec3(0.025, 0.018, 0.055);

    float t = pow(clamp((height + 1.0) * 0.5, 0.0, 1.0), 1.35);

    vec3 daySky      = mix(dayHorizon, dayZenith, t);
    vec3 twilightSky = mix(twilightHorizon, twilightZenith, t);
    vec3 nightSky    = mix(nightHorizon, nightZenith, t);
    vec3 skyColor    = daySky * dayFactor + twilightSky * twilightFactor + nightSky * nightFactor;

    // In the moon's shadow the sky overhead goes dark, while daylight from beyond it still shows
    // all around the horizon
    vec3 shadowZenith  = vec3(0.035, 0.050, 0.120);
    vec3 shadowHorizon = vec3(0.62, 0.36, 0.20);
    skyColor += mix(shadowZenith, shadowHorizon, pow(1.0 - clamp(height, 0.0, 1.0), 7.0)) * eclipseFactor;

    // ================== SUN GLOW & DISC ==================
    MoonView moon    = viewMoon(rayDir, moonDirNorm);
    float discFactor = smoothstep(-3.0, 1.0, sunElevation);

    // The sun is mostly glare. Around an eclipse that gives way to a disc that the moon can cover
    float sunRadius = u_sunDiscRadius * MOON_ANGULAR_RADIUS;
    float sunAngle  = acos(clamp(dot(rayDir, sunDirNorm), -1.0, 1.0));
    float discEdge  = clamp(fwidth(sunAngle), 0.00002, 0.005);
    float cleanDisc = 1.0 - smoothstep(sunRadius - discEdge, sunRadius + discEdge, sunAngle);
    float sunDisc   = mix(pow(sunDot, 16000.0), cleanDisc, u_sunMoonNear) * (1.0 - moon.cover);
    skyColor += sunDisc * vec3(1.05, 0.98, 0.85) * 3.0 * discFactor;

    // The glare is in the air in front of the moon, and fades as the sun is covered
    float glare   = mix(1.0, 0.5 * u_sunVisible, u_sunMoonNear * (1.0 - smoothstep(0.8, 1.0, u_sunVisible)));
    float sunGlow = pow(sunDot, 800.0) * 1.5 * glare;
    skyColor += sunGlow * u_sunColor.rgb * u_sunColor.a;

    float totality = 1.0 - smoothstep(0.0, 0.015, u_sunVisible);
    if (totality > 0.0) {
        skyColor += corona(rayDir, sunDirNorm, sunRadius) * totality * discFactor * (1.0 - moon.cover);
    }

    // The last sliver of sun shines like a diamond on a ring
    float sliver = smoothstep(0.0, 0.0008, u_sunVisible) * (1.0 - smoothstep(0.004, 0.02, u_sunVisible));
    if (sliver > 0.0) {
        vec3  awayFromMoon = normalize(sunDirNorm - moonDirNorm * dot(sunDirNorm, moonDirNorm));
        vec3  diamondDir   = normalize(sunDirNorm + awayFromMoon * sunRadius);
        float fromDiamond  = acos(clamp(dot(rayDir, diamondDir), -1.0, 1.0)) / sunRadius;
        skyColor += vec3(1.0, 0.97, 0.90) * sliver * discFactor
                  * (1.6 * exp(-fromDiamond * fromDiamond * 14.0) + 0.35 * exp(-fromDiamond * 2.6));
    }

    // ================== GOLDEN HOUR / TWILIGHT GLOW ==================
    float golden = pow(sunDot, 6.0) * 1.8 * twilightFactor;
    skyColor += golden * vec3(1.0, 0.65, 0.35);

    // ================== STARS / CUBEMAP ==================
    float nightSkyFactor = 1.0 - smoothstep(-12.0, -3.0, sunElevation);
    if (u_useSkyCubemap) {
        vec3 starDir = u_starRotationMatrix * rayDir;
        vec3 stars   = texture(u_skyCubemap, starDir).rgb * u_skyExposure;

        float extinction = exp(-0.22 * (1.0 - height));
        stars *= mix(1.0, extinction, nightSkyFactor);

        // The moon hides the stars behind it, but not the air in front of it
        vec3 toneMapped = stars / (stars + vec3(1.0)) * (1.0 - moon.cover);
        skyColor  = mix(skyColor, toneMapped, nightSkyFactor * 0.95);
        skyColor += toneMapped * totality * f.day * 0.6;
    }

    // ================== MOON ==================
    vec3 moonAlbedo = texture(u_moonTexture, moon.uv).rgb;
    if (moon.cover > 0.0)
    {
        float skyBrightness = clamp(dayFactor + twilightFactor * 0.8, 0.0, 1.0);
        vec3  light = moonlight(moon, moonAlbedo, moonDirNorm, sunDirNorm, skyBrightness);

        // Air takes the blue out of it, more so when the moon is low
        float airmass      = 1.0 / max(moonDirNorm.y, 0.01);
        vec3  rayleighBeta = vec3(0.051, 0.100, 0.275);
        light *= exp(-rayleighBeta * airmass) * smoothstep(0.0, 0.02, moonDirNorm.y);

        // The sky is in front of the moon, so moonlight can only add to it. Its dark side is
        // therefore exactly as bright as the sky around it
        skyColor = 1.0 - (1.0 - min(skyColor, 1.0)) * (1.0 - clamp(light, 0.0, 1.0) * moon.cover);
    }

    // ================== HORIZON HAZE ==================
    float haze = pow(1.0 - clamp(height, -0.1, 1.0), 7.0) * 0.12;
    skyColor += haze * vec3(0.75, 0.68, 0.60) * (dayFactor * 0.6 + twilightFactor * 0.9);

    // ================== HEIGHT FOG ==================
    float camHeightAboveBase = u_cameraPos.y - u_fogBaseHeight;
    float fogAmount = computeHeightFogAmount(
        rayDir, 
        camHeightAboveBase, 
        u_fogDensity, 
        u_fogHeightFalloff
    );

    float dayLightFactor = dayLightingFactor(sunElevation);
    vec3  fogColor       = mix(u_fogColorNight.rgb, u_fogColorDay.rgb, dayLightFactor);
    skyColor             = mix(skyColor, fogColor, fogAmount);

    return skyColor;
}

#endif // COMMON_SKY_GLSL