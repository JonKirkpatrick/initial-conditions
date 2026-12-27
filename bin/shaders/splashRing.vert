#version 410 core

layout(location = X) in vec4 a_ring; // xy = from the middle of the map in metres, z = first radius, w = age
layout(location = X) in vec4 a_look; // x = slope, y = foam, z = seconds it lasts

out vec2 v_offset; // Metres from the middle of the ring
flat out vec4 v_shape; // Radius now, radians per metre, slope, first radius
flat out vec2 v_foam;  // Radius, amount

uniform float u_reach; // Metres from the middle of the map to its edge

void main()
{
    float size  = a_ring.z;
    float age   = a_ring.w;
    float left  = 1.0 - age / a_look.z;

    // Bigger things make longer waves, and longer waves run faster
    float waveLength = clamp(1.3 * size, 0.45, 2.5);
    float k          = 6.2831853 / waveLength;
    float front      = size + sqrt(9.81 / k) * age;

    v_shape = vec4(front, k, a_look.x * left * smoothstep(0.0, 0.12, age), size);
    v_foam  = vec2(size * (1.1 + 1.2 * (1.0 - exp(-1.5 * age))), a_look.y * left * left);

    vec2 corner = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0;
    v_offset    = corner * max(front + 2.0 * waveLength, v_foam.x);
    gl_Position = vec4((a_ring.xy + v_offset) / u_reach, 0.0, 1.0);
}
