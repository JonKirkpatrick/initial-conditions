#version 410 core
// minimapRoad.vert - the roads of the small map, as lines that never get thinner than one can see.

layout(location = 0) in vec2  a_place; // World X and Z of the middle of the road
layout(location = 1) in vec2  a_aside; // Which way from there, 1 long at the edge
layout(location = 2) in float a_half;  // Half its width, in metres

uniform vec2  u_mapPlace;
uniform vec2  u_mapAhead;
uniform vec2  u_mapAnchor;
uniform vec2  u_mapSize;
uniform float u_mapScale;
uniform float u_mapLeast; // Half the width that it has at least, in pixels
uniform float u_mapBorder; // Pixels more on either side

void main()
{
    vec2 right = vec2(-u_mapAhead.y, u_mapAhead.x);
    vec2 away  = a_place - u_mapPlace;
    vec2 pixel = vec2(dot(away, right), -dot(away, u_mapAhead)) / u_mapScale + u_mapAnchor;
    vec2 aside = vec2(dot(a_aside, right), -dot(a_aside, u_mapAhead));
    pixel += aside * (max(a_half / u_mapScale, u_mapLeast) + u_mapBorder);
    gl_Position = vec4(pixel.x / u_mapSize.x * 2.0 - 1.0, 1.0 - pixel.y / u_mapSize.y * 2.0, 0.0, 1.0);
}
