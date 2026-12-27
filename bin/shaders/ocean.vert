#version 410 core

#include "ubos/camera.glsl"
#include "ubos/environment.glsl"
#include "common/water.glsl"

layout(location = X) in vec3 a_pos;

out vec3 FragPos;

uniform mat4 u_model;
uniform float u_time;

void main()
{
    vec4 worldPos = u_model * vec4(a_pos, 1.0);
    vec2 gridPos  = worldPos.xz;

    for (int i = 0; i < WAVES; ++i) {
        Wave  wave   = seaWave(i);
        float phase  = wavePhase(wave, gridPos, u_time);
        float height = wave.steepness * wave.waveLength / (2.0 * 3.14159265);
        worldPos.xz += wave.direction * height * cos(phase);
        worldPos.y  += height * sin(phase);
    }

    FragPos     = worldPos.xyz;
    gl_Position = u_proj * u_view * worldPos;
}
