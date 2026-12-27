// ==============================================================================
// == orbData.glsl ==============================================================
// == Per-instance orb transform/pose data. Shared by every orb pass: vertex  ===
// == shaders fill it from instance attributes (orbAttributes.glsl) and pass ===
// == it flat to the fragment shaders for compound-shape reconstruction. =======
// ==============================================================================
#ifndef ORB_DATA_GLSL
#define ORB_DATA_GLSL

struct OrbData {
    vec4 centreAndSpeciesIdx;               // xyz = centre,        w = species
    vec4 forwardAndRadius;                  // xyz = forward,       w = radius
    vec4 rightPadded;                       // xyz = right,         w = lower eyelid height
    vec4 upPadded;                          // xyz = up,            w = upper eyelid slant
    vec4 gazeDirDilationAndEyelidClosure;   // xy  = gazeDir,       zw = Dilation and Eylid
};

#endif // ORB_DATA_GLSL
