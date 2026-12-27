#version 410 core

#include "ubos/camera.glsl"
#include "ubos/environment.glsl"
#include "ubos/atmosphere.glsl"
#include "common/celestial.glsl"
#include "common/shadows.glsl"
#include "common/clouds.glsl"
#include "common/water.glsl"
#include "common/optics.glsl"
#include "common/fog.glsl"
#include "common/gBuffer.glsl"

in vec3 FragPos;

out vec4 FragColor;

uniform vec3      u_nightAmbientFloor;
uniform float     u_time;
uniform sampler2D u_skyMap;  // See common/water.glsl
uniform sampler2D u_ripples; // RG: slope of small waves that run along x, B: slope squared

// ================== SURFACE ==================

struct Surface {
    vec2  slope;     // Rise per metre along x and z
    float roughness; // Mean square of the slopes too small to see here
};

void addRipples(inout Surface surface, vec2 xz, float tile, float angle, float strength)
{
    vec2  heading = turned(windHeading(), angle);
    float speed   = 0.5 * sqrt(9.81 * tile / 8.0 / 6.2831853); // Most of their waves are 1/8 of a tile
    vec2  place   = vec2(dot(xz, heading) - speed * u_time, dot(xz, vec2(-heading.y, heading.x))) / tile;

    vec3 ripples = texture(u_ripples, place).rgb;
    surface.slope     += strength * (heading * ripples.x + vec2(-heading.y, heading.x) * ripples.y);
    surface.roughness += strength * strength * max(ripples.z - dot(ripples.xy, ripples.xy), 0.0);
}

// What is too fine for the pixel turns from slope into roughness, so that far water shimmers less
// and reflects a wider part of the sky
Surface seaSurface(vec2 xz)
{
    Surface surface = Surface(vec2(0.0), 0.0004);
    for (int i = 0; i < WAVES; ++i) {
        Wave  wave   = seaWave(i);
        float across = fwidth(dot(wave.direction, xz)) / wave.waveLength; // Waves per pixel
        float seen   = 1.0 - smoothstep(0.12, 0.5, across);
        surface.slope     += wave.direction * wave.steepness * cos(wavePhase(wave, xz, u_time)) * seen;
        surface.roughness += 0.5 * wave.steepness * wave.steepness * (1.0 - seen * seen);
    }

    // Measured at sea, the mean square slope grows evenly with the wind
    float strength = sqrt((0.0005 + 0.005 * u_windSpeed) / 3.0);
    addRipples(surface, xz, 31.0,  0.25, strength);
    addRipples(surface, xz, 11.3, -0.45, strength);
    addRipples(surface, xz,  3.7,  0.10, strength);
    return surface;
}

// ================== REFLECTION ==================

// Averages the sky over the tilts that the unseen ripples have. RGB is its light times the share
// of light that the water reflects, A that share
vec4 reflectSky(Surface surface, vec3 viewDir)
{
    const float OFFSET[4] = float[4](-1.4, -0.5, 0.5, 1.4);
    const float SHARE[4]  = float[4](0.18, 0.32, 0.32, 0.18);

    // Tilts towards the viewer and away move the reflection most when looking along the water
    float spread  = sqrt(surface.roughness * 0.5);
    vec2  towards = viewDir.xz / max(length(viewDir.xz), 0.001);

    vec2  middle = skyMapPlace(reflect(-viewDir, vec3(0.0, 1.0, 0.0)));
    float blur   = 1.2 * spread * float(textureSize(u_skyMap, 0).x) * 0.5;

    vec4  sum   = vec4(0.0);
    float total = 0.0001;
    for (int i = 0; i < 4; ++i) {
        vec2  slope  = surface.slope - towards * spread * OFFSET[i];
        vec3  normal = normalize(vec3(-slope.x, 1.0, -slope.y));
        float facing = dot(normal, viewDir);
        if (facing <= 0.0) continue; // Hidden behind the wave's own crest

        vec3 direction = reflect(-viewDir, normal);
        direction.y    = abs(direction.y); // Bounces off the next wave

        float share = schlickFresnel(0.02, facing);
        float seen  = SHARE[i] * facing / normal.y;
        sum   += vec4(textureLod(u_skyMap, skyMapPlace(direction), log2(max(blur, 2.0))).rgb * share, share) * seen;
        total += seen;
    }
    return sum / total;
}

// Sparkle of the sun or moon: the share of ripples here that tilt just right to mirror it
float glitter(Surface surface, vec3 viewDir, vec3 lightDir)
{
    vec3  halfway  = normalize(viewDir + lightDir);
    vec2  away     = -halfway.xz / max(halfway.y, 0.01) - surface.slope;
    float variance = surface.roughness + 0.002; // The light is not a point
    float share    = exp(-dot(away, away) / variance) / (3.14159265 * variance);
    float up4      = pow(max(halfway.y, 0.1), 4.0);
    return schlickFresnel(0.02, dot(viewDir, halfway)) * share / (4.0 * up4 * max(viewDir.y, 0.08));
}

void main()
{
    // 1. Manual depth discard check
    vec2 screenUV = gl_FragCoord.xy / u_viewportSize;
    float terrainDepth = texture(u_gDepth, screenUV).r;
    float waterDepth = gl_FragCoord.z;
    if (terrainDepth + 0.00001 < waterDepth) 
    {
        discard;
    }

    // 2. Thickness & Shoreline Fade
    float terrainLinear   = linearizeDepth(terrainDepth, u_nearPlane, u_farPlane);
    float waterLinear     = linearizeDepth(waterDepth, u_nearPlane, u_farPlane);
    float depthDifference = terrainLinear - waterLinear;
    float shoreFade       = clamp(depthDifference * 0.5, 0.1, 1.0);

    // 3. Day/Night cycle scalars matching deferred pass
    vec3 sunDirNorm        = normalize(u_sunDir);
    float sunElevation     = sunElevationDegrees(sunDirNorm);

    vec3 viewDir     = normalize(u_cameraPos - FragPos);
    Surface surface  = seaSurface(FragPos.xz);
    vec3 norm        = normalize(vec3(-surface.slope.x, 1.0, -surface.slope.y));

    DayNightFactors factors = computeDayNightFactors(sunElevation);
    float dayFactor         = factors.day;
    float nightFactor       = factors.night;
    float twilightFactor    = factors.twilight;
    float dayLightingFactor = dayLightingFactor(sunElevation);

    // 4. Base Water Body & Direct Ambient/Diffuse Lighting
    vec3 waterAlbedo  = vec3(0.01, 0.18, 0.36); 
    vec3 dayFloor     = vec3(0.04, 0.06, 0.09);
    vec3 nightFloor   = u_nightAmbientFloor; 
    vec3 ambientFloor = mix(nightFloor, dayFloor, dayLightingFactor);
    vec3 skyAmbient   = (u_sunColor.rgb * 0.15 + cloudAmbient()) * dayLightingFactor + ambientFloor;
    vec3 ambientLight = skyAmbient * waterAlbedo;

    float sunLambert         = max(dot(norm, sunDirNorm), 0.0);
    int cascade              = selectCascade(FragPos);
    float shadowContribution = computeShadow(FragPos, vec3(0.0, 1.0, 0.0), sunDirNorm, cascade);
    float sunlight           = shadowContribution * cloudShadow(FragPos, sunDirNorm);
    vec3 diffuseLight        = u_sunColor.rgb * sunLambert * waterAlbedo * sunlight * dayLightingFactor;

    // 5. Sky Reflection. Land that shades the water also hides some of the sky from it
    vec4 reflection = reflectSky(surface, viewDir);
    reflection.rgb *= mix(0.6, 1.0, shadowContribution);
    vec3 finalColor = (ambientLight + diffuseLight) * (1.0 - reflection.a) + reflection.rgb;

    // 6. Glitter of the sun, or of the moon at night
    CloudLight light = currentCloudLight();
    float reaches    = sunElevation > -6.5 ? sunlight : textureLod(u_skyMap, skyMapPlace(light.direction), 2.0).a;
    vec3 sparkle     = light.direct * 3.0 * glitter(surface, viewDir, light.direction)
                     * reaches * smoothstep(-0.02, 0.04, light.direction.y);
    finalColor      += min(sparkle, vec3(1.5));

    // 8. Exponential Height Fog Pass
    vec3 rayDir               = normalize(FragPos - u_cameraPos);
    float rayLen              = length(FragPos - u_cameraPos);
    float camHeightAboveBase  = u_cameraPos.y - u_fogBaseHeight;
    float fogAmount = computeHeightFogAmount(
        rayDir, 
        rayLen, 
        camHeightAboveBase, 
        u_fogDensity, 
        u_fogHeightFalloff
    );

    vec3 fogColor   = cloudyFog(mix(u_fogColorNight.rgb, u_fogColorDay.rgb, dayLightingFactor));
    finalColor      = mix(finalColor, fogColor, fogAmount);

    // The bed shows through shallow water, but not through a reflection
    float bodyOpacity = mix(0.85, 0.98, smoothstep(2.0, 12.0, depthDifference));
    FragColor = vec4(finalColor, mix(bodyOpacity, 1.0, reflection.a) * shoreFade);
}
