// ==============================================================================
// == Orb Fancy Character Table Uniform Buffer Block ============================
// == Layout and capacity must match OrbFancyUBO.h ==============================
// == Local axes: x = forward, y = left, z = up, in units of the orb radius.   ==
// ==============================================================================
#ifndef ORB_FANCY_UBO_GLSL
#define ORB_FANCY_UBO_GLSL

struct OrbFancyShape {
    vec4 bodyScaleAndEyeRadius;             // xyz = body semi-axes,     w = eye radius
    vec4 eyeCentreAndSpecies;               // xyz = left eye centre,    w = species index
    vec4 partCentreAndPitch;                // xyz = extra part centre,  w = pitch in radians
    vec4 partScale;                         // xyz = part semi-axes,     w = spare
    vec4 boundsCentre;                      // xyz = box centre,         w = enclosing sphere radius
    vec4 boundsHalfSize;                    // xyz = box half size,      w = spare
    vec4 bodyColour;                        // rgb = colour,             w = spare
    vec4 partColour;                        // rgb = colour,             w = spare
    vec4 textureLayers;                     // body diffuse/normal, part diffuse/normal, -1 = none
};

const int kMaxFancies = 32;

layout (std140) uniform OrbFancyTable {
    OrbFancyShape fancy[kMaxFancies];
};

#endif // ORB_FANCY_UBO_GLSL
