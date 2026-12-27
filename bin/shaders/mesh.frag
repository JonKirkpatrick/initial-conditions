#version 410 core

in vec3 v_normal;
flat in uint v_material;

layout(location = X) out vec4 outAlbedo;
layout(location = X) out vec4 outNormal;
layout(location = X) out vec4 outIndices;
layout(location = X) out vec4 outRetro;

void main()
{
    // Both sides are drawn, so thin shapes such as leaves and canvas work as single faces
    vec3 normal = normalize(gl_FrontFacing ? v_normal : -v_normal);
    float materialID = float(v_material) / 255.0;

    outAlbedo  = vec4(1.0); // The lighting pass multiplies in the material's colour
    outNormal  = vec4(normal, 1.0);
    outIndices = vec4(materialID, 0.0, materialID, 0.0);
    outRetro   = vec4(0.0);
}
