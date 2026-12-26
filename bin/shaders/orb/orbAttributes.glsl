// ==============================================================================
// == orbAttributes.glsl ========================================================
// == Per-instance vertex attributes for the orb passes. Vertex shaders only;  ==
// == requires orb/orbData.glsl first. Locations come from                     ==
// == shader_locations.json and must match OrbInstanceBuffer.h.                ==
// ==============================================================================
#ifndef ORB_ATTRIBUTES_GLSL
#define ORB_ATTRIBUTES_GLSL

layout(location = X) in vec4 a_orbCentreAndSpeciesIdx;
layout(location = X) in vec4 a_orbForwardAndRadius;
layout(location = X) in vec4 a_orbRightPadded;
layout(location = X) in vec4 a_orbUpPadded;
layout(location = X) in vec4 a_orbGazeDirDilationAndEyelidClosure;

OrbData readOrbAttributes()
{
    return OrbData(
        a_orbCentreAndSpeciesIdx,
        a_orbForwardAndRadius,
        a_orbRightPadded,
        a_orbUpPadded,
        a_orbGazeDirDilationAndEyelidClosure
    );
}

#endif // ORB_ATTRIBUTES_GLSL
