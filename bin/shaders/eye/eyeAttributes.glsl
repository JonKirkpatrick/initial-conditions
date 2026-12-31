// ==============================================================================
// == eyeAttributes.glsl ========================================================
// == Per-instance vertex attributes of the eyes. Vertex shaders only;         ==
// == requires eye/eyeData.glsl first. Locations come from                     ==
// == shader_locations.json and must match EyeInstanceBuffer.h.                ==
// ==============================================================================
#ifndef EYE_ATTRIBUTES_GLSL
#define EYE_ATTRIBUTES_GLSL

layout(location = X) in vec4 a_eyeCentreAndSpeciesIdx;
layout(location = X) in vec4 a_eyeForwardAndRadius;
layout(location = X) in vec4 a_eyeRightPadded;
layout(location = X) in vec4 a_eyeUpPadded;
layout(location = X) in vec4 a_eyeGazeDirDilationAndEyelidClosure;

EyeData readEyeAttributes()
{
    return EyeData(
        a_eyeCentreAndSpeciesIdx,
        a_eyeForwardAndRadius,
        a_eyeRightPadded,
        a_eyeUpPadded,
        a_eyeGazeDirDilationAndEyelidClosure
    );
}

#endif // EYE_ATTRIBUTES_GLSL
