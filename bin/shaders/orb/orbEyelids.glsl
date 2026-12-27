// ==============================================================================
// == orbEyelids.glsl ===========================================================
// == Where the eyelids cover an eye. Shared by orbCreature.frag and           ==
// == orbFancy.frag so that every character makes the same faces.              ==
// ==                                                                          ==
// == Requires orb/orbData.glsl.                                               ==
// ==============================================================================
#ifndef ORB_EYELIDS_GLSL
#define ORB_EYELIDS_GLSL

struct Eyelids {
    float cover;    // 0 = bare eye, 1 = lid
    float edge;     // 1 on the edge of a lid, 0 away from it
    float edgeUp;   // Which way that edge faces: 1 = up (lower lid), -1 = down (upper lid)
};

// Position on the unit eye: outward = away from the other eye, up = the character's up
Eyelids eyelidsAt(float outward, float up, OrbData orb)
{
    const float LIP = 0.03;
    float closure = orb.gazeDirDilationAndEyelidClosure.w;
    float raise   = orb.rightPadded.w;
    float slant   = orb.upPadded.w;

    // The upper lid comes down over the eye like a visor, higher on one side if slanted
    float upperEdge = mix(0.6, -1.0, closure);
    float height    = up * cos(slant) - outward * sin(slant);
    float upper     = smoothstep(upperEdge, upperEdge + LIP, height);

    // The lower lid bulges up in the middle
    float lowerEdge = mix(-1.05, 0.0, raise) - 0.5 * raise * outward * outward;
    float lower     = 1.0 - smoothstep(lowerEdge - LIP, lowerEdge, up);

    Eyelids lids;
    lids.cover  = max(upper, lower);
    lids.edge   = 4.0 * lids.cover * (1.0 - lids.cover);
    lids.edgeUp = upper > lower ? -1.0 : 1.0;
    return lids;
}

#endif // ORB_EYELIDS_GLSL
