#version 410 core

// The eyes of animals that are meshes. They look and feel like those in orbFancy.frag

#include "orb/orbData.glsl"
#include "ubos/species.glsl"
#include "orb/orbEyelids.glsl"

flat in OrbData v_eye;
in vec3 v_unitPos;

uniform vec3 u_lidColours[128]; // One for each species

layout(location = X) out vec4 outAlbedo;
layout(location = X) out vec4 outNormal;
layout(location = X) out vec4 outIndices;
layout(location = X) out vec4 outRetro;

const float MATERIAL_BODY = 0.0; // Indices into materials.json
const float MATERIAL_EYE  = 1.0;
const float PUPIL_SIZE    = 0.30; // Relative to the iris at a dilation of 1

vec2 packOctahedral(vec3 v)
{
    v /= (abs(v.x) + abs(v.y) + abs(v.z));
    vec2 signV = vec2(v.x >= 0.0 ? 1.0 : -1.0, v.y >= 0.0 ? 1.0 : -1.0);
    return v.z >= 0.0 ? v.xy : (1.0 - abs(v.yx)) * signV;
}

void main()
{
    vec3 unitPos = normalize(v_unitPos);
    mat3 basis   = mat3(v_eye.forwardAndRadius.xyz, -v_eye.rightPadded.xyz, v_eye.upPadded.xyz);
    float side   = v_eye.forwardAndRadius.w < 0.0 ? 1.0 : -1.0; // Which way is outwards

    const float maxGazeSpread = 0.57735027;
    vec2 gaze    = v_eye.gazeDirDilationAndEyelidClosure.xy * maxGazeSpread;
    vec3 gazeDir = normalize(vec3(1.0, -gaze.x, gaze.y));

    SpeciesData look  = species[int(v_eye.centreAndSpeciesIdx.w)];
    float irisRadius  = look.irisColourAndRadius.w;
    float pupilRadius = irisRadius * min(PUPIL_SIZE * v_eye.gazeDirDilationAndEyelidClosure.z, 0.9);
    float offGaze     = 1.0 - dot(unitPos, gazeDir);

    vec3  albedo    = offGaze < irisRadius ? look.irisColourAndRadius.rgb : look.scleraColour.rgb;
    float pupilMask = offGaze < pupilRadius ? 1.0 : 0.0;
    vec3  normal    = unitPos;
    float material  = MATERIAL_EYE;
    albedo         *= 1.0 - pupilMask;

    Eyelids lids = eyelidsAt(unitPos.y * side, unitPos.z, v_eye);
    albedo = mix(albedo, u_lidColours[int(v_eye.centreAndSpeciesIdx.w)], lids.cover);
    normal = normalize(mix(normal, vec3(0.0, 0.0, lids.edgeUp), lids.edge * 0.5));
    if (lids.cover > 0.5)
    {
        material  = MATERIAL_BODY;
        pupilMask = 0.0;
    }

    outAlbedo  = vec4(albedo, 1.0);
    outNormal  = vec4(normalize(basis * normal), 1.0);
    outIndices = vec4(material / 255.0, v_eye.centreAndSpeciesIdx.w / 255.0, 1.0, 0.0);
    outRetro   = vec4(packOctahedral(basis * gazeDir) * 0.5 + 0.5, pupilMask, 1.0);
}
