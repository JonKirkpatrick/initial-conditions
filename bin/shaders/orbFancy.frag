#version 410 core

#include "common/raySphere.glsl"
#include "orb/orbData.glsl"
#include "ubos/species.glsl"
#include "ubos/orbFancy.glsl"
#include "orb/orbFancyCompound.glsl"
#include "ubos/camera.glsl"

flat in OrbData v_orb;

uniform sampler2DArray u_fancyTex;  // Diffuse and normal maps, selected by OrbFancyShape.textureLayers

// G-Buffer Slots
layout(location = X) out vec4 outAlbedo;
layout(location = X) out vec4 outNormal;
layout(location = X) out vec4 outIndices;
layout(location = X) out vec4 outRetro;

const float PI                = 3.1415926535;
const float MATERIAL_BODY     = 0.0;            // Indices into materials.json
const float MATERIAL_EYE      = 1.0;
const float PUPIL_SIZE        = 0.30;           // Pupil size relative to the iris at full dilation

// ==============================================================================
// == Helpers ===================================================================
// ==============================================================================

Ray cameraRay(vec2 fragCoord)
{
    vec2  ndc        = (fragCoord / u_viewportSize) * 2.0 - 1.0;
    float halfTanFov = tan(u_fovY * 0.5);
    float aspect     = u_viewportSize.x / u_viewportSize.y;

    return Ray(u_cameraPos, normalize(u_cameraForward
        + ndc.x * aspect * halfTanFov * u_cameraRight
        + ndc.y * halfTanFov * u_cameraUp));
}

vec2 packOctahedral(vec3 v)
{
    v /= (abs(v.x) + abs(v.y) + abs(v.z));
    vec2 signV = vec2(v.x >= 0.0 ? 1.0 : -1.0, v.y >= 0.0 ? 1.0 : -1.0);
    return v.z >= 0.0 ? v.xy : (1.0 - abs(v.yx)) * signV;
}

// Same wrapping as Blender's UV sphere: the middle of the image faces forward
vec2 sphereUV(vec3 unitPos)
{
    return vec2(atan(unitPos.y, unitPos.x) / (2.0 * PI) + 0.5,
                acos(clamp(unitPos.z, -1.0, 1.0)) / PI);
}

// The mip level comes from distance and size. Screen derivatives would break where parts
// meet, along silhouettes and at the back of the sphere where u wraps around.
float mipLevel(vec3 semiAxes, float radius, float t, float facing)
{
    float size       = radius * pow(semiAxes.x * semiAxes.y * semiAxes.z, 1.0 / 3.0);
    float pixelWorld = t * 2.0 * tan(u_fovY * 0.5) / u_viewportSize.y;
    float texels     = float(textureSize(u_fancyTex, 0).y) / (PI * size) * pixelWorld;
    return log2(max(texels / sqrt(max(facing, 0.05)), 1.0));
}

vec3 surfaceColour(vec3 unitPos, vec3 colour, float layer, float lod)
{
    return layer < 0.0 ? colour : colour * textureLod(u_fancyTex, vec3(sphereUV(unitPos), layer), lod).rgb;
}

vec3 bumpedUnitNormal(vec3 unitPos, float layer, float lod)
{
    float ring = length(unitPos.xy);
    if (layer < 0.0 || ring < 1e-4) return unitPos;

    vec3 n;
    n.xy = textureLod(u_fancyTex, vec3(sphereUV(unitPos), layer), lod).rg * 2.0 - 1.0;
    n.z  = sqrt(max(0.0, 1.0 - dot(n.xy, n.xy)));

    vec3 east  = vec3(-unitPos.y, unitPos.x, 0.0) / ring;
    vec3 south = vec3(unitPos.xy * unitPos.z / ring, -ring);
    return normalize(n.x * east + n.y * south + n.z * unitPos);
}

// ==============================================================================
// == Main ======================================================================
// ==============================================================================

void main()
{
    OrbFancyShape shape = fancy[int(v_orb.centreAndSpeciesIdx.w)];
    vec3  centre        = v_orb.centreAndSpeciesIdx.xyz;
    float radius        = v_orb.forwardAndRadius.w;
    mat3  basis         = fancyBasis(v_orb);

    Ray      ray   = cameraRay(gl_FragCoord.xy);
    Ray      local = fancyLocalRay(ray, centre, basis, radius);
    FancyHit hit   = intersectOrbFancy(local, shape);
    if (hit.type == FANCY_NONE) discard;

    vec3  worldPos  = ray.origin + hit.t * ray.dir;
    vec3  bodyScale = shape.bodyScaleAndEyeRadius.xyz;
    vec3  viewLocal = -normalize(local.dir);

    // Decode gaze direction from compact 2D representation
    const float maxGazeSpread = 0.57735027;
    vec2 gaze    = v_orb.gazeDirDilationAndEyelidClosure.xy * maxGazeSpread;
    vec3 gazeDir = normalize(vec3(1.0, -gaze.x, gaze.y));

    vec3  albedo;
    vec3  normal;                   // In the character's local axes
    float material  = MATERIAL_BODY;
    float pupilMask = 0.0;

    if (hit.type == FANCY_BODY)
    {
        float lod = mipLevel(bodyScale, radius, hit.t, dot(normalize(hit.unitPos / bodyScale), viewLocal));
        albedo    = surfaceColour(hit.unitPos, shape.bodyColour.rgb, shape.textureLayers.x, lod);
        normal    = normalize(bumpedUnitNormal(hit.unitPos, shape.textureLayers.y, lod) / bodyScale);
    }
    else if (hit.type == FANCY_PART)
    {
        vec3 partScale    = shape.partScale.xyz;
        mat3 partRotation = fancyPartRotation(shape);
        float lod = mipLevel(partScale, radius, hit.t,
                               dot(partRotation * normalize(hit.unitPos / partScale), viewLocal));
        albedo    = surfaceColour(hit.unitPos, shape.partColour.rgb, shape.textureLayers.z, lod);
        normal    = partRotation * normalize(bumpedUnitNormal(hit.unitPos, shape.textureLayers.w, lod) / partScale);
    }
    else
    {
        normal = hit.unitPos;

        // Iris and pupil sizes are measured as 1 - cos(angle from the gaze direction)
        SpeciesData eye    = species[int(shape.eyeCentreAndSpecies.w)];
        float irisRadius   = eye.irisColourAndRadius.w;
        float pupilRadius  = irisRadius * PUPIL_SIZE * v_orb.gazeDirDilationAndEyelidClosure.z;
        float offGaze      = 1.0 - dot(hit.unitPos, gazeDir);

        albedo    = offGaze < irisRadius ? eye.irisColourAndRadius.rgb : eye.scleraColour.rgb;
        pupilMask = offGaze < pupilRadius ? 1.0 : 0.0;
        albedo   *= 1.0 - pupilMask;
        material  = MATERIAL_EYE;

        // Eyelid, lowered from the top of the eye and coloured like the body behind it
        const float lipWidth = 0.03;
        float threshold      = mix(-0.6, 1.0, v_orb.gazeDirDilationAndEyelidClosure.w);
        float lid            = smoothstep(threshold, threshold - lipWidth, -hit.unitPos.z);
        if (lid > 0.0)
        {
            vec3 eyeCentre = shape.eyeCentreAndSpecies.xyz;
            eyeCentre.y   *= hit.type == FANCY_LEFT_EYE ? 1.0 : -1.0;
            vec3 localPos  = eyeCentre + hit.unitPos * shape.bodyScaleAndEyeRadius.w;
            float lod      = mipLevel(bodyScale, radius, hit.t, 1.0);
            vec3 skin      = surfaceColour(normalize(localPos / bodyScale), shape.bodyColour.rgb,
                                           shape.textureLayers.x, lod);
            albedo         = mix(albedo, skin, lid);

            // Round off the edge of the lid
            float lip      = 4.0 * lid * (1.0 - lid);
            normal         = normalize(mix(normal, vec3(0.0, 0.0, -1.0), lip * 0.5));

            if (lid > 0.5)
            {
                material  = MATERIAL_BODY;
                pupilMask = 0.0;
            }
        }
    }

    // The surface is ray cast rather than a mesh, so depth has to be written explicitly
    vec4 clipPos  = u_viewProj * vec4(worldPos, 1.0);
    gl_FragDepth  = (clipPos.z / clipPos.w) * 0.5 + 0.5;

    outAlbedo     = vec4(albedo, 1.0);
    outNormal     = vec4(normalize(basis * normal), 1.0);
    outIndices    = vec4(material / 255.0, shape.eyeCentreAndSpecies.w / 255.0, 1.0, 0.0);
    outRetro      = vec4(packOctahedral(basis * gazeDir) * 0.5 + 0.5, pupilMask, 1.0);
}
