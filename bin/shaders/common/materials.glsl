// The colours and surfaces of everything. The layout must match MaterialTable.h

struct MaterialData {
    vec4  albedoTint;
    float roughness;
    float metallic;
    float emissiveIntensity;
    float specularReflectance;
};

uniform samplerBuffer u_materials; // Two texels for each

MaterialData materialAt(int index)
{
    vec4 surface = texelFetch(u_materials, index * 2 + 1);
    return MaterialData(texelFetch(u_materials, index * 2), surface.x, surface.y, surface.z, surface.w);
}
