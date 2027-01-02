#version 410 core

// One model by itself at noon. Its colours are lit as in lighting.frag, without all that only a world has

#include "common/materials.glsl"

uniform mat4  u_previewLight;
uniform vec3  u_previewEye;
uniform vec3  u_previewSun;
uniform vec3  u_previewAround; // The colour behind it, which the ground fades into
uniform float u_previewReach;  // Metres from the middle at which the ground has gone
uniform sampler2DShadow u_previewShadow;

in vec3 v_place;
in vec3 v_normal;
flat in uint v_material;

out vec4 FragColor;

float sunAt(vec3 normal)
{
    vec3  start = (u_previewLight * vec4(v_place + normal * 0.004 * u_previewReach, 1.0)).xyz * 0.5 + 0.5;
    vec2  texel = 1.0 / vec2(textureSize(u_previewShadow, 0));
    float lit   = 0.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            lit += texture(u_previewShadow, vec3(start.xy + vec2(x, y) * texel, start.z));
    return lit / 9.0;
}

void main()
{
    MaterialData material = materialAt(int(v_material));
    vec3 normal = normalize(gl_FrontFacing ? v_normal : -v_normal);
    vec3 view   = normalize(u_previewEye - v_place);

    const vec3 SUN = vec3(1.0, 0.96, 0.88);
    vec3  sky      = SUN * 0.15 + vec3(0.04, 0.06, 0.09) + vec3(0.10, 0.12, 0.15) * (0.5 + 0.5 * normal.y); // Brighter above, as there are no neighbours to shade it
    float direct   = max(dot(normal, u_previewSun), 0.0) * sunAt(normal);
    float shine    = pow(max(dot(normal, normalize(u_previewSun + view)), 0.0), mix(256.0, 4.0, material.roughness)) * material.specularReflectance;
    vec3  colour   = material.albedoTint.rgb * (sky + SUN * direct) + SUN * shine * direct;
    FragColor = vec4(mix(colour, u_previewAround, smoothstep(0.55, 1.0, length(v_place.xz) / u_previewReach)), 1.0);
}
