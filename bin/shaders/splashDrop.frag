#version 410 core

#include "ubos/camera.glsl"
#include "ubos/environment.glsl"
#include "ubos/atmosphere.glsl"
#include "common/celestial.glsl"
#include "common/clouds.glsl"
#include "common/fog.glsl"

in vec2 v_across;
in vec3 FragPos;

out vec4 FragColor;

uniform vec3 u_nightAmbientFloor;

void main()
{
    float cover = 1.0 - smoothstep(0.35, 1.0, dot(v_across, v_across));
    if (cover <= 0.0) discard;

    // As the foam in ocean.frag, but lit from all sides
    vec3  sunDir  = normalize(u_sunDir);
    float day     = dayLightingFactor(sunElevationDegrees(sunDir));
    vec3  ambient = (u_sunColor.rgb * 0.15 + cloudAmbient()) * day + mix(u_nightAmbientFloor, vec3(0.04, 0.06, 0.09), day);
    vec3  light   = ambient * 1.5 + u_sunColor.rgb * 0.6 * smoothstep(-0.05, 0.2, sunDir.y) * cloudShadow(FragPos, sunDir) * day;
    vec3  colour  = vec3(0.80, 0.85, 0.88) * light;

    vec3  ray = FragPos - u_cameraPos;
    float fog = computeHeightFogAmount(normalize(ray), length(ray), u_cameraPos.y - u_fogBaseHeight, u_fogDensity, u_fogHeightFalloff);
    colour    = mix(colour, cloudyFog(mix(u_fogColorNight.rgb, u_fogColorDay.rgb, day)), fog);

    FragColor = vec4(colour, cover * 0.75);
}
