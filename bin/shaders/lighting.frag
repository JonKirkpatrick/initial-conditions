#version 410 core

#include "ubos/camera.glsl"
#include "ubos/environment.glsl"
#include "ubos/atmosphere.glsl"
#include "ubos/species.glsl"
#include "common/materials.glsl"
#include "common/celestial.glsl"
#include "common/clouds.glsl"
#include "common/shadows.glsl"
#include "common/optics.glsl"
#include "common/fog.glsl"
#include "common/underwater.glsl"
#include "common/gBuffer.glsl"

// ==============================================================================
// == Input / Output Context & Samplers =========================================
// ==============================================================================
in vec2 v_uv;
out vec4 FragColor;

uniform vec3  u_nightAmbientFloor;
uniform float u_headlampIntensity;
uniform float u_headlampRange;
uniform float u_headlampEnabled;
uniform vec4  u_headlampPos;       // Worn by the player, who may not be where the camera is. w = its glow to all sides
uniform vec4  u_headlampDirection; // w = how strongly eyes shine back at it

const int LIGHTS = 8, BLOCKERS = 8;   // Must match LightingPass.h
uniform int  u_lightCount;
uniform vec4 u_lights[LIGHTS * 2];    // First xyz = place, w = reach in metres, and then rgb = colour, w = metres at which half is left
uniform int  u_blockerCount;
uniform vec4 u_blockers[BLOCKERS];    // Round things in the light of the first one. w = radius

uniform sampler2D u_ssaoTex;

// Share of the light of a fire that gets past whoever stands around it
float pastBlockers(vec3 place, vec3 towards, float away)
{
    float share = 1.0;
    for (int i = 0; i < u_blockerCount; ++i) {
        vec3  offset = u_blockers[i].xyz - place;
        float radius = u_blockers[i].w;
        float along  = dot(offset, towards);
        if (along <= 0.0 || along >= away) continue;

        // The further off the shadow falls, the softer. Nobody shades themselves: their own shape does that
        float beside = length(offset - towards * along);
        float soft   = radius * (0.25 + 0.5 * along / max(away - along, 0.3));
        float dark   = 1.0 - smoothstep(radius * 0.9 - soft, radius * 0.9 + soft, beside);
        share *= 1.0 - dark * min(radius / soft, 1.0) * smoothstep(radius * 1.05, radius * 1.5, length(offset));
    }
    return share;
}

// What fires add to a surface, before its colour
vec3 fireLight(vec3 place, vec3 normal)
{
    vec3 sum = vec3(0.0);
    for (int i = 0; i < u_lightCount; ++i) {
        vec4  light = u_lights[i * 2], colour = u_lights[i * 2 + 1];
        vec3  way   = light.xyz - place;
        float away  = length(way);
        if (away >= light.w) continue;
        way /= max(away, 0.001);

        // Flames are tall and light the ground at a flat angle, as with the headlamp
        const float FLATTER = 0.6, AROUND = 0.07; // What the land throws back reaches the sides that face away
        float facing = mix(AROUND, 1.0, pow(max(dot(normal, way), 0.0), FLATTER));
        float near   = away / colour.w, end = 1.0 - away * away / (light.w * light.w);
        float strong = facing * end * end / (1.0 + near * near);
        if (i == 0) strong *= pastBlockers(place, way, away);
        sum += colour.rgb * strong;
    }
    const float BRIGHTEST = 1.7; // Never reached, so that what is close by keeps its colours
    return BRIGHTEST * (1.0 - exp(-sum / BRIGHTEST));
}

void main()
{
    float depth = texture(u_gDepth, v_uv).r;
    if (depth >= 1.0) {
        if (!eyeIsUnderwater()) discard;

        // Nothing but water in that direction, up to the surface that is drawn over this
        vec3  sun   = normalize(u_sunDir);
        float day   = dayLightingFactor(sunElevationDegrees(sun));
        vec3  sky   = (u_sunColor.rgb * 0.15 + cloudAmbient()) * day + mix(u_nightAmbientFloor, vec3(0.04, 0.06, 0.09), day);
        vec3  ray   = normalize(fromCameraToPixel(v_uv, 1.0, u_proj, u_view));
        FragColor    = vec4(waterAhead(ray, 200.0, u_sunColor.rgb * day * cloudShadow(u_cameraPos, sun), sky, sun), 1.0);
        gl_FragDepth = 1.0;
        return;
    }

    // Leaves the depth of the land in the window, so that the sea behind it is skipped
    gl_FragDepth = depth;

    // Unpack surface properties from G-Buffer
    vec4 albedoSample  = texture(u_gAlbedo, v_uv);
    vec3 normal        = normalize(texture(u_gNormal, v_uv).xyz);
    vec4 indicesSample = texture(u_gIndices, v_uv);
    vec4 retroSample   = texture(u_gRetro, v_uv);

    vec3 albedo        = albedoSample.rgb;

    // --- DUAL MATERIAL UNPACKING ---
    int speciesAndPage = int(indicesSample.g * 255.0 + 0.5);
    int speciesIdx     = speciesAndPage & 127;
    int primaryMatID   = int(indicesSample.r * 255.0 + 0.5);
    int secondaryMatID = int(indicesSample.b * 255.0 + 0.5);
    if (speciesAndPage > 127) { // A model, see mesh.frag. It has one material, but there are more than 256 to choose from
        primaryMatID  += secondaryMatID * 256;
        secondaryMatID = primaryMatID;
    }
    float matBlend     = indicesSample.a;

    // Fetch both materials from the material table
    MaterialData matA = materialAt(primaryMatID);
    MaterialData matB = materialAt(secondaryMatID);

    // Blend material properties
    vec4  matAlbedoTint         = mix(matA.albedoTint, matB.albedoTint, matBlend);
    float matRoughness          = mix(matA.roughness, matB.roughness, matBlend);
    float matMetallic           = mix(matA.metallic, matB.metallic, matBlend);
    float matSpecularReflectance = mix(matA.specularReflectance, matB.specularReflectance, matBlend);
    
    vec3 worldPos      = u_cameraPos + fromCameraToPixel(v_uv, linearizeDepth(depth, u_nearPlane, u_farPlane), u_proj, u_view);
    vec3 viewDir       = normalize(u_cameraPos - worldPos);

    vec3 sunDirNorm = normalize(u_sunDir);
    float sunElevation = sunElevationDegrees(sunDirNorm);
    
    // Smoothly transition ambient from -8.0° (night) up to 12.0° (full day)
    float dayLightingFactor = dayLightingFactor(sunElevation);

    float ssao = texture(u_ssaoTex, v_uv).r;
    vec3 dayFloor        = vec3(0.04, 0.06, 0.09);
    vec3 nightFloor      = u_nightAmbientFloor; 
    vec3 ambientFloor    = mix(nightFloor, dayFloor, dayLightingFactor);
    vec3 skyColor        = (u_sunColor.rgb * 0.15 + cloudAmbient()) * dayLightingFactor + ambientFloor;
    vec3 ambientLight    = skyColor * albedo * matAlbedoTint.rgb * ssao;

    // 2. Diffuse Sun Light Calculation
    vec3 sunDirection  = normalize(u_sunDir);
    float sunLambert   = max(dot(normal, sunDirection), 0.0);
    
    int cascade                 = selectCascade(worldPos);
    float shadowContribution    = computeShadow(worldPos, normal, sunDirection, cascade) * cloudShadow(worldPos, sunDirection);

    vec3 sunShare = vec3(1.0);
    if (eyeIsUnderwater()) {
        sunShare      = sunInWater(worldPos, sunDirection);
        ambientLight *= skyInWater(worldPos);
    }

    // --- SPECULAR REFLECTION (Data-Driven via Blended Material) ---
    vec3 halfDir      = normalize(sunDirection + viewDir);
    float specAngle   = max(dot(normal, halfDir), 0.0);

    // Convert blended roughness from MaterialData (0.0 = glossy, 1.0 = rough) to shininess exponent
    float shininess   = mix(128.0, 2.0, clamp(matRoughness, 0.05, 1.0)); 
    float specular    = pow(specAngle, shininess) * matSpecularReflectance;

    vec3 specColor    = u_sunColor.rgb * specular * shadowContribution * dayLightingFactor;
    
    vec3 diffuseLight = (u_sunColor.rgb * sunLambert * albedo * matAlbedoTint.rgb + specColor) 
                    * shadowContribution * dayLightingFactor * sunShare;

    // 3. Player Headlamp Light
    float lampIntensityMask = 0.0;
    vec3  toLamp            = viewDir;
    if (u_headlampEnabled > 0.5) {
        vec3 lightToFrag   = worldPos - u_headlampPos.xyz;
        float distToFrag   = length(lightToFrag);
        vec3 toFragDir     = normalize(lightToFrag);
        toLamp             = -toFragDir;

        float distFalloff  = pow(max(0.0, 1.0 - distToFrag / u_headlampRange), 1.6);
        float nearFade     = smoothstep(0.0, 1.0, distToFrag);
        float spotCos      = dot(u_headlampDirection.xyz, toFragDir);
        float ahead        = max(spotCos, 0.0);
        float strength     = distFalloff * nearFade * u_headlampIntensity;
        if (eyeIsUnderwater()) strength *= 1.8; // The eye gets used to the dark

        // Eyes only shine back in the middle of the beam
        lampIntensityMask  = (pow(ahead, 48.0) + pow(ahead, 6.0) * 0.08) * strength;

        // Lets whoever wears it be seen
        const float GLOW_REACH = 4.0; // Metres
        float glow = u_headlampPos.w * pow(max(0.0, 1.0 - distToFrag / GLOW_REACH), 2.0) * (0.55 - 0.45 * dot(normal, toFragDir));
        diffuseLight += vec3(1.0, 0.95, 0.85) * glow * albedo * matAlbedoTint.rgb;

        float flood        = (pow(ahead, 14.0) + pow(ahead, 4.0) * 0.2) * strength;
        if (flood > 0.001) {
            // The ground is lit at a very flat angle. This brightens it without dazzling on what faces the lamp
            const float FLATTER   = 0.55;
            const float BRIGHTEST = 1.7; // Never reached, so that what is close by keeps its colours
            float lampLambert   = pow(max(-dot(normal, toFragDir), 0.0), FLATTER);
            vec3  lampColour    = vec3(1.0, 0.95, 0.85);
            float lit           = BRIGHTEST * (1.0 - exp(-lampLambert * flood / BRIGHTEST));
            diffuseLight       += lampColour * lit * albedo * matAlbedoTint.rgb;
        }
    }

    // 4. Campfires
    diffuseLight += fireLight(worldPos, normal) * albedo * matAlbedoTint.rgb;

    // 5. Retroreflective Shine
    vec3 retroContribution = vec3(0.0);
    float pupilEligibility = retroSample.b;

    if (pupilEligibility > 0.5 && lampIntensityMask > 0.0) {
        SpeciesData sp = species[speciesIdx];
        
        if (sp.tapetumColourAndPresence.w > 0.5) {
            vec2 packedGaze = retroSample.rg * 2.0 - 1.0;
            vec3 gazeDirWorld;
            gazeDirWorld.xy = packedGaze;
            gazeDirWorld.z  = 1.0 - abs(packedGaze.x) - abs(packedGaze.y);
            if (gazeDirWorld.z < 0.0) {
                gazeDirWorld.xy = (1.0 - abs(gazeDirWorld.yx)) * vec2(packedGaze.x >= 0.0 ? 1.0 : -1.0, packedGaze.y >= 0.0 ? 1.0 : -1.0);
            }
            gazeDirWorld = normalize(gazeDirWorld);

            // Shines back at the lamp, so it has to look at both the lamp and the camera
            float alignment        = max(min(dot(viewDir, gazeDirWorld), dot(toLamp, gazeDirWorld)), 0.0);
            float retroReflection  = pow(alignment, 16.0) * lampIntensityMask;
            
            retroContribution      = sp.tapetumColourAndPresence.xyz * retroReflection * 15.0 * u_headlampDirection.w;
        }
    }

    if (eyeIsUnderwater()) {
        vec3  toPixel = worldPos - u_cameraPos;
        float away    = length(toPixel);
        vec3  seen    = (ambientLight + diffuseLight + retroContribution) * throughWater(away);
        vec3  sun     = u_sunColor.rgb * dayLightingFactor * cloudShadow(u_cameraPos, sunDirection);
        FragColor     = vec4(seen + waterAhead(toPixel / max(away, 0.001), away, sun, skyColor, sunDirection), 1.0);
        return;
    }

    // 6. Exponential Height Fog Pass
    vec3  rayDir             = normalize(worldPos - u_cameraPos);
    float rayLen             = length(worldPos - u_cameraPos);
    float camHeightAboveBase = u_cameraPos.y - u_fogBaseHeight;

    float fogAmount = computeHeightFogAmount(
        rayDir, 
        rayLen, 
        camHeightAboveBase, 
        u_fogDensity, 
        u_fogHeightFalloff
    );

    vec3 fogColor   = cloudyFog(mix(u_fogColorNight.rgb, u_fogColorDay.rgb, dayLightingFactor));
    vec3 finalColor = ambientLight + diffuseLight + retroContribution;
    finalColor      = mix(finalColor, fogColor, fogAmount);

    FragColor       = vec4(finalColor, 1.0);
}