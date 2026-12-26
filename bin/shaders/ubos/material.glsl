// ==============================================================================
// == Material Table Uniform Buffer Block =======================================
// == Layout and capacity must match MaterialUBO.h ==============================
// ==============================================================================

struct MaterialData {
    vec4  albedoTint;
    float roughness;
    float metallic;
    float emissiveIntensity;
    float specularReflectance;
    vec2  uvScale;
    vec2  uvOffset;
    uint  materialFlags;
    float spare0;
    float spare1;
    float spare2;
};

// 256 entries x 64 bytes = 16 KB, the smallest block size OpenGL guarantees.
const int kMaxMaterials = 256;

layout (std140, binding = 4) uniform MaterialTable {
    MaterialData material[kMaxMaterials];
};
