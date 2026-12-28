#version 410 core

#include "ubos/camera.glsl"
#include "ubos/environment.glsl"
#include "common/celestial.glsl"
#include "common/water.glsl"
#include "common/optics.glsl"

// Panes that mirror a bit of the sky. Drawn over the finished picture, with premultiplied colours

in vec3 v_normal;
in vec3 v_fromCamera;

out vec4 FragColor;

uniform sampler2D u_skyMap;     // See common/water.glsl
uniform vec4      u_underwater; // As in common/underwater.glsl: x = 1 if the eye is below the surface

void main()
{
    vec3 viewDir = -normalize(v_fromCamera);
    vec3 normal  = normalize(v_normal);
    if (dot(normal, viewDir) < 0.0) normal = -normal;

    vec3  mirrored = reflect(-viewDir, normal);
    float upwards  = smoothstep(-0.25, 0.15, mirrored.y); // Below the horizon it mirrors dark land or sea
    mirrored.y     = abs(mirrored.y);

    float share = schlickFresnel(0.04, dot(normal, viewDir));
    vec3  sky   = textureLod(u_skyMap, skyMapPlace(mirrored), 1.0).rgb * mix(0.25, 1.0, upwards);
    vec3  above = textureLod(u_skyMap, skyMapPlace(vec3(0.0, 1.0, 0.0)), 6.0).rgb;

    // A small bright spot where it mirrors the sun
    vec3  sunDir = normalize(u_sunDir);
    float spot   = pow(max(dot(reflect(-viewDir, normal), sunDir), 0.0), 600.0) * dayLightingFactor(sunElevationDegrees(sunDir));

    // From inside, and in the water, there is much less to mirror
    float near   = smoothstep(0.4, 2.0, length(v_fromCamera));
    float shown  = mix(0.35, 1.0, near) * mix(1.0, 0.3, u_underwater.x);
    const float TINT = 0.05;
    vec3  colour = (sky * share + u_sunColor.rgb * spot * 2.0) * shown + above * vec3(0.55, 0.85, 0.9) * TINT * shown;
    FragColor    = vec4(colour, (share + TINT) * shown);
}
