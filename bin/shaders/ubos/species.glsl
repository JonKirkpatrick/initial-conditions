// ==============================================================================
// == Species Appearance Table Uniform Buffer Block =============================
// == Layout and capacity must match SpeciesUBO.h ===============================
// ==============================================================================

struct SpeciesData {
    vec4 irisColourAndRadius;               // xyz = irisColour,    w = irisRadius
    vec4 scleraColour;                      // xyz = scleraColour,  w = spare
    vec4 tapetumColourAndPresence;          // xyz = tapetumColour, w = presence (0 or 1)
};

const int kMaxSpecies = 256;

layout (std140, binding = 3) uniform SpeciesTable {
    SpeciesData species[kMaxSpecies];
};
