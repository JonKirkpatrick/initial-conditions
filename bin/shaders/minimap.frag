#version 410 core
// minimap.frag - the land of the small map, in flat colours: water, and what covers the land.

#include "common/terrain.glsl"
#include "common/inlandWater.glsl"
#include "common/cover.glsl"

uniform vec2  u_mapPlace;  // World X and Z of whoever is on it
uniform vec2  u_mapAhead;  // The way that is up
uniform vec2  u_mapAnchor; // Where they are, in pixels from the top left
uniform vec2  u_mapSize;   // Pixels
uniform float u_mapScale;  // Metres per pixel
uniform float u_seaLevel;
uniform vec4  u_mapWater;

in vec2 v_uv;
out vec4 fragColor;

void main()
{
    vec2 right = vec2(-u_mapAhead.y, u_mapAhead.x);
    vec2 pixel = vec2(v_uv.x, 1.0 - v_uv.y) * u_mapSize - u_mapAnchor;

    // Four places in each pixel, so that shores have no steps
    vec3 colour = vec3(0.0);
    for (int i = 0; i < 4; i++)
    {
        vec2 at = pixel + (vec2(i & 1, i >> 1) - 0.5) * 0.5;
        vec2 xz = u_mapPlace + (right * at.x - u_mapAhead * at.y) * u_mapScale;
        vec2 gridUV;
        float height = worldXZToGridUV(xz, gridUV) ? terrainHeight(gridUV) : NO_DATA_HEIGHT;
        colour += height <= max(u_seaLevel, inlandWater(xz)) ? u_mapWater.rgb : coverLooksAt(xz).rgb;
    }
    fragColor = vec4(colour / 4.0, 1.0);
}
