#version 410 core

#include "ubos/camera.glsl"
#include "ubos/atmosphere.glsl"
#include "common/optics.glsl"
#include "common/fog.glsl"

in vec2      v_across;
in vec3      FragPos;
flat in vec4 v_colour;
flat in vec2 v_burnt;

out vec4 FragColor;

uniform sampler2D u_gDepth;

void main()
{
    vec3  colour = v_colour.rgb;
    float shape;
    if (v_burnt.x < 0.0) {
        float r = length(v_across);
        if (r >= 1.0) discard;
        shape   = v_colour.a < 0.0 ? pow(1.0 - r, 2.0) : 0.45 * pow(1.0 - r, 2.5) + 1.4 * smoothstep(0.26, 0.10, r);
        if (v_colour.a >= 0.0) colour = mix(colour, vec3(max(colour.r, max(colour.g, colour.b))), 0.3 * smoothstep(0.22, 0.05, r));
    } else {
        // A drop with its tip up, which waves and gets eaten away from its edge
        float up    = v_across.y * 0.5 + 0.5;
        float wave  = 0.16 * up * sin(up * 5.0 - v_burnt.x * 9.0 + v_burnt.y * 40.0);
        float wide  = 0.86 * sqrt(clamp(up * 4.0, 0.0, 1.0)) * pow(1.0 - up, 0.75);
        float inside = 1.0 - abs(v_across.x + wave) / max(wide, 0.001);
        shape   = smoothstep(0.0, 0.35, inside) * smoothstep(0.0, 0.12, up) * (1.0 - smoothstep(0.55, 1.0, v_burnt.x));
        if (shape <= 0.0) discard;
        colour += vec3(0.25, 0.22, 0.10) * smoothstep(0.3, 0.9, inside) * (1.0 - v_burnt.x);

        // Soft where it goes into the logs or the ground
        float behind = linearizeDepth(texture(u_gDepth, gl_FragCoord.xy / u_viewportSize).r, u_nearPlane, u_farPlane);
        shape *= clamp((behind - linearizeDepth(gl_FragCoord.z, u_nearPlane, u_farPlane)) / 0.12, 0.0, 1.0);
    }

    vec3  ray = FragPos - u_cameraPos;
    float fog = computeHeightFogAmount(normalize(ray), length(ray), u_cameraPos.y - u_fogBaseHeight, u_fogDensity, u_fogHeightFalloff);
    shape *= 1.0 - fog;
    FragColor = vec4(colour * shape, clamp(v_colour.a * shape, 0.0, 1.0));
}
