#version 410 core

in vec2 v_offset;
flat in vec4 v_shape;
flat in vec2 v_foam;

layout(location = X) out vec4 outMark; // RG: slope along world X and Z, B: foam

void main()
{
    float away   = length(v_offset);
    float behind = (away - v_shape.x) * v_shape.y; // Radians
    float wave   = cos(behind) * exp(-behind * behind / 30.0);
    float slope  = v_shape.z * wave * sqrt(v_shape.w / max(away, v_shape.w)); // Thins out as it widens

    // Pushed outwards, so thickest near the rim
    float place = away / v_foam.x;
    float foam  = v_foam.y * mix(0.45, 1.0, smoothstep(0.3, 0.8, place)) * (1.0 - smoothstep(0.75, 1.0, place));
    outMark    = vec4(v_offset / max(away, 0.001) * slope, foam, 0.0);
}
