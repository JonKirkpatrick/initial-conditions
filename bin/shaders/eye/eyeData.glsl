// ==============================================================================
// == eyeData.glsl ==============================================================
// == One eye: where it is, where it looks, and how its lids are. Vertex       ==
// == shaders fill it from instance attributes (eyeAttributes.glsl) and pass   ==
// == it flat to the fragment shader.                                          ==
// ==============================================================================
#ifndef EYE_DATA_GLSL
#define EYE_DATA_GLSL

struct EyeData {
    vec4 centreAndSpeciesIdx;               // xyz = centre,        w = species
    vec4 forwardAndRadius;                  // xyz = forward,       w = radius
    vec4 rightPadded;                       // xyz = right,         w = lower eyelid height
    vec4 upPadded;                          // xyz = up,            w = upper eyelid slant
    vec4 gazeDirDilationAndEyelidClosure;   // xy  = gazeDir,       zw = Dilation and Eylid
};

#endif // EYE_DATA_GLSL
