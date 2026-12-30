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
};

// 512 entries x 32 bytes = 16 KB, the smallest block size OpenGL guarantees.
const int kMaxMaterials = 512;

layout (std140) uniform MaterialTable {
    MaterialData material[kMaxMaterials];
};
