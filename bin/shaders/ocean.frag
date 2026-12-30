#version 410 core

#include "ubos/camera.glsl"
#include "ubos/environment.glsl"
#include "ubos/atmosphere.glsl"
#include "common/celestial.glsl"
#include "common/shadows.glsl"
#include "common/clouds.glsl"
#include "common/terrain.glsl"
#include "common/water.glsl"
#include "common/inlandWater.glsl"
#include "common/optics.glsl"
#include "common/fog.glsl"
#include "common/gBuffer.glsl"
#include "common/underwater.glsl"

in vec3 FragPos;
in vec2 v_restXZ; // Where this bit of water would be without waves
in vec3 v_still;  // xy = metres it rises per metre along x and z, z = height without waves. Rivers run down

out vec4 FragColor;

uniform vec3      u_nightAmbientFloor;
uniform sampler2D u_skyMap;  // See common/water.glsl
uniform sampler2D u_ripples; // RG: slope of small waves that run along x, B: slope squared, A: lace of foam
uniform vec4      u_rippleLayers[3]; // xy = heading divided by tile size, zw = offset at u_waveOrigin
uniform sampler2D u_splashMap;  // RG: slope of rings on the water, B: foam
uniform vec3      u_splashArea; // xy = middle of that map, z = metres to its edge
uniform float     u_rippleStrength;
uniform float     u_whitecaps;       // 0 in light wind, 1 in strong wind

// ================== LAKES AND RIVERS ==================

const float MOUTH = 0.05; // Metres above the sea from which water is inland. Must match Land::inlandAt

bool isInland() { return v_still.z > u_seaLevel + MOUTH; }

// How steeply a river runs, from 0 on a lake
float steepness() { return length(v_still.xy); }

// Metres per second, as Land::seaAt has it
vec2 currentHere()
{
    float steep = steepness();
    return steep < 0.0001 ? vec2(0.0) : -v_still.xy / steep * min(7.0 * sqrt(steep), 2.5);
}

// Height of the ground below
float bedAt(vec2 xz) { return u_seaLevel - seaDepth(xz); }

// ================== CABINS ==================

const int CABINS = 4; // Must match OceanPass.h
uniform vec4 u_cabins[CABINS * 2]; // Of boats. First xyz = place, w = 1 if there is one, and then its rotation as a quaternion

// Whether the sea has to stay out of here. Follows the shape of art/vehicles/watercraft.blend
bool isInCabin(vec3 place)
{
    for (int i = 0; i < CABINS; ++i) {
        vec4 cabin = u_cabins[i * 2], turn = u_cabins[i * 2 + 1];
        if (cabin.w < 0.5) continue;
        vec3 offset = place - cabin.xyz;
        if (dot(offset, offset) > 2.5) continue;
        vec3  inside = offset + 2.0 * cross(-turn.xyz, cross(-turn.xyz, offset) + turn.w * offset);
        float up     = max(inside.y - 0.335, 0.0) / 0.90;
        if (inside.y < -0.13 || up >= 1.0) continue;
        float wide = inside.y < 0.335 ? 0.58 : 0.625 * pow(1.0 - up * up, 0.225);
        if (length(inside.xz / vec2(1.0, 1.25)) < wide) return true;
    }
    return false;
}

// ================== SURFACE ==================

struct Surface {
    vec2  slope;     // Rise per metre along x and z
    float roughness; // Mean square of the slopes too small to see here
    float squeeze;   // How far crests bunch up: 0 on flat water, 1 where they would fold over
};

// What is too fine for the pixel turns from slope into roughness, so that far water shimmers less
// and reflects a wider part of the sky
Surface seaSurface(vec2 xz, float shelter, float fromShore)
{
    Surface surface = Surface(vec2(0.0), 0.0004, 0.0);
    vec2 acrossPixel = dFdx(xz), downPixel = dFdy(xz);
    for (int i = 0; i < WAVES; ++i) {
        vec2  wave      = u_waves[i].xy;
        float k         = length(wave);
        float steepness = u_waves[i].z * k * shelter * openShare(fromShore, 6.2831853 / k);
        float perPixel  = (abs(dot(wave, acrossPixel)) + abs(dot(wave, downPixel))) / 6.2831853;
        float seen      = 1.0 - smoothstep(0.12, 0.5, perPixel);
        surface.roughness += 0.5 * steepness * steepness * (1.0 - seen * seen);
        if (seen <= 0.0) continue;

        float phase      = wavePhase(i, xz);
        surface.slope   += wave / k * steepness * cos(phase) * seen;
        surface.squeeze += steepness * sin(phase) * seen;
    }
    surface.slope /= max(1.0 - surface.squeeze, 0.3);

    const float AGAIN = 2.0; // Seconds
    vec2 current = currentHere();
    bool runs    = dot(current, current) > 0.01;
    for (int i = 0; i < 3; ++i) {
        vec2 across  = u_rippleLayers[i].xy;
        vec2 place   = xz - u_waveOrigin;
        place        = vec2(dot(place, across), dot(place, vec2(-across.y, across.x))) + u_rippleLayers[i].zw;
        vec3 ripples = texture(u_ripples, place).rgb;
        if (runs) // Carried along for a while, then again from the start. The one takes over from the other
        {
            vec2 off    = vec2(dot(current, across), dot(current, vec2(-across.y, across.x))) * AGAIN;
            vec2 passed = fract(u_underwater.z / AGAIN + vec2(0.0, 0.5));
            ripples = mix(texture(u_ripples, place - off * passed.x).rgb, texture(u_ripples, place - off * passed.y + 0.37).rgb,
                          abs(2.0 * passed.x - 1.0)) * (1.0 + 3.0 * smoothstep(0.0, 0.1, steepness()));
        }

        vec2 heading = normalize(across);
        surface.slope     += u_rippleStrength * (heading * ripples.x + vec2(-heading.y, heading.x) * ripples.y);
        surface.roughness += u_rippleStrength * u_rippleStrength * max(ripples.z - dot(ripples.xy, ripples.xy), 0.0);
    }
    return surface;
}

// Share of the water that foam covers: where crests spill over in strong wind, and where waves
// reach the shore
float foamCover(Surface surface, float bed, float splashed, ShoreWave wave)
{
    float crest = FragPos.y - v_still.z;
    float depth = max(FragPos.y - bed, 0.0);

    float whitecaps = smoothstep(0.10, 0.34, surface.squeeze) * u_whitecaps;
    float breaking  = smoothstep(0.15, 0.6, crest / max(depth, 0.15)) * (1.0 - smoothstep(1.5, 3.5, depth));
    float edge      = mix(0.35, 0.75, smoothstep(-0.12, 0.15, crest)) * (1.0 - smoothstep(0.1, 0.7, depth));

    if (isInland()) // Lakes just lap at their shore, and rapids are white
    {
        float rapid = smoothstep(0.04, 0.35, steepness());
        edge     = 0.7 * rapid;
        breaking = 0.0;
    }

    // A wave that breaks spills over here and there along its crest, and leaves a trail that slowly
    // dissolves
    float surf = 0.0;
    if (wave.breaking > 0.0) {
        float place  = 0.5 + 0.25 * sin(0.23 * v_restXZ.x + 0.9 * sin(0.11 * v_restXZ.y)) + 0.25 * sin(0.19 * v_restXZ.y - 0.8 * sin(0.13 * v_restXZ.x));
        float torn   = texture(u_ripples, v_restXZ.yx / 13.7).a;
        float spills = wave.breaking * smoothstep(0.1, 0.7, 0.75 * place + 0.35 * torn);
        float front  = smoothstep(0.90 + 0.05 * torn, 1.0, wave.sinceCrest);
        surf = spills * max(0.85 * front, 0.85 * exp(-2.4 * wave.sinceCrest) - 0.1);
    }
    splashed = max(splashed, surf);
    float amount    = clamp(max(max(whitecaps, splashed), max(breaking, edge)), 0.0, 1.0);
    if (amount <= 0.0) return 0.0;

    // The lace moves along with the water. It fills in as foam gets thicker
    vec2  passed = fract(u_underwater.z * 0.5 + vec2(0.0, 0.5)), run = currentHere() * 2.0;
    vec2  one = v_restXZ - run * passed.x, two = v_restXZ - run * passed.y;
    float lace = 0.6 * texture(u_ripples, one / 5.3).a + 0.4 * texture(u_ripples, one.yx / 1.9).a;
    if (dot(run, run) > 0.01)
        lace = mix(lace, 0.6 * texture(u_ripples, two / 5.3).a + 0.4 * texture(u_ripples, two.yx / 1.9).a, abs(2.0 * passed.x - 1.0));
    return smoothstep(1.0 - amount, 1.35 - amount, lace) * min(amount * 2.0, 1.0);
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
        float facing = max(dot(normal, viewDir), 0.02); // Some lie behind the wave's own crest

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

// The surface from below: a round window to the sky straight above, and a mirror around it
vec3 surfaceFromBelow(Surface surface, vec3 normal, vec3 viewDir, vec3 sunDir, vec3 sun, vec3 sunAtEye, vec3 sky, float foam)
{
    vec3  ray  = -viewDir;
    float away = length(FragPos - u_cameraPos);

    // Seen at a slant, a wave can show a side that should face away
    float facing = dot(ray, normal);
    if (facing < 0.03) normal = normalize(normal + ray * (0.03 - facing));

    float mirrored = 1.0;
    vec3  colour   = vec3(0.0);
    vec3  through  = refract(ray, -normal, 1.333);
    if (dot(through, through) > 0.0) {
        mirrored = schlickFresnel(0.02, max(dot(through, normal), 0.0));
        through.y  = max(through.y, 0.02);
        float blur = 0.5 * sqrt(surface.roughness) * float(textureSize(u_skyMap, 0).x) * 0.5;
        vec3  above = textureLod(u_skyMap, skyMapPlace(normalize(through)), log2(max(blur, 2.0))).rgb;
        above  += min(sun * 9.0 * pow(max(dot(normalize(through), sunDir), 0.0), 350.0), vec3(4.0));
        colour  = above * (1.0 - mirrored);
    }

    // The mirror shows the water below, lit from above
    vec3 down   = reflect(ray, -normal);
    vec3 deeper = WATER_GLOW * (sky + sun * 0.35) * exp(-WATER_FADE * 3.0 * max(-down.y, 0.0)) * 0.8;
    colour     += deeper * mirrored;
    colour      = mix(colour, (sky + sun * 0.4) * vec3(0.45, 0.62, 0.64), foam * 0.7);
    return colour * throughWater(away) + waterAhead(ray, away, sunAtEye, sky, sunDir);
}

void main()
{
    if (isInCabin(FragPos)) discard;

    // The sea lies below everything, also below lakes whose bed is lower
    bool inland = isInland();
    if (!inland) {
        float lake = inlandWater(FragPos.xz);
        if (lake > u_seaLevel + MOUTH && lake > bedAt(FragPos.xz)) discard;
    }

    // 1. Depth of what lies behind the water. Water behind land never gets here
    vec2 screenUV = gl_FragCoord.xy / u_viewportSize;
    float terrainDepth = texture(u_gDepth, screenUV).r;
    float waterDepth = gl_FragCoord.z;

    // 2. Thickness & Shoreline Fade
    float terrainLinear   = linearizeDepth(terrainDepth, u_nearPlane, u_farPlane);
    float waterLinear     = linearizeDepth(waterDepth, u_nearPlane, u_farPlane);
    float depthDifference = terrainLinear - waterLinear;
    float shoreFade       = clamp(depthDifference * 0.5, 0.1, 1.0);

    // 3. Day/Night cycle scalars matching deferred pass
    vec3 sunDirNorm        = normalize(u_sunDir);
    float sunElevation     = sunElevationDegrees(sunDirNorm);

    vec3 viewDir     = normalize(u_cameraPos - FragPos);
    float restDepth  = v_still.z - bedAt(v_restXZ);
    vec4 shore       = inland ? vec4(0.0) : shoreAt(v_restXZ);
    const float CALM = 0.3; // Share of the sea's waves that lakes have
    Surface surface  = seaSurface(v_restXZ, shoreShelter(restDepth) * (inland ? CALM : 1.0), shore.z);
    surface.slope   += v_still.xy;

    ShoreWave towardsShore = shoreWave(shore, v_restXZ, restDepth);
    float perPixel  = towardsShore.steepest * (length(dFdx(v_restXZ)) + length(dFdy(v_restXZ))) / 6.2831853;
    float seen      = 1.0 - smoothstep(0.12, 0.5, perPixel);
    surface.slope     += towardsShore.slope * seen;
    surface.roughness += 0.5 * dot(towardsShore.slope, towardsShore.slope) * (1.0 - seen);

    // Rings around whatever moves in the water
    vec2 onMap  = (FragPos.xz - u_splashArea.xy) / u_splashArea.z;
    vec3 splash = texture(u_splashMap, onMap * 0.5 + 0.5).rgb * (1.0 - smoothstep(0.8, 0.98, length(onMap)));
    surface.slope += splash.xy;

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

    // Low sun shines through the crests of waves in front of it
    float throughCrest = max(FragPos.y - v_still.z + 0.2, 0.0) * pow(max(dot(-viewDir, sunDirNorm), 0.0), 3.0);
    diffuseLight      += u_sunColor.rgb * vec3(0.01, 0.16, 0.14) * min(throughCrest, 1.0) * sunlight * dayLightingFactor;

    if (eyeIsUnderwater()) {
        float bed   = bedAt(FragPos.xz);
        float foam  = foamCover(surface, bed, min(splash.z, 0.6), towardsShore);
        vec3  sun   = u_sunColor.rgb * dayLightingFactor * sunlight;
        vec3  atEye = u_sunColor.rgb * dayLightingFactor * cloudShadow(u_cameraPos, sunDirNorm);
        FragColor   = vec4(surfaceFromBelow(surface, norm, viewDir, sunDirNorm, sun, atEye, skyAmbient, foam), 1.0);
        return;
    }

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

    // 7. Foam
    float foam      = foamCover(surface, bedAt(FragPos.xz), min(splash.z, 0.6), towardsShore);
    float foamSun   = max(dot(normalize(vec3(-surface.slope.x, 2.0, -surface.slope.y)), sunDirNorm), 0.0);
    vec3  foamLight = skyAmbient * 1.5 + u_sunColor.rgb * foamSun * sunlight * dayLightingFactor;
    finalColor      = mix(finalColor, vec3(0.80, 0.85, 0.88) * foamLight, foam);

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

    // The bed shows through shallow water, but not through a reflection or foam
    float bodyOpacity = mix(0.85, 1.0, smoothstep(2.0, 12.0, depthDifference));
    FragColor = vec4(finalColor, mix(mix(bodyOpacity, 1.0, reflection.a) * shoreFade, 1.0, foam * smoothstep(0.0, 0.1, depthDifference)));
}
