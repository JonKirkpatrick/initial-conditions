#version 410 core
// minimapScreen.frag - the small map as a screen with round corners, in a bezel that glows with the headlamp.

uniform sampler2D u_tex;
uniform vec2  u_mapSize;    // Pixels of the map itself
uniform vec4  u_mapFrame;   // Pixels: margin around it, width of the bezel, radius of its corners, width of its light
uniform float u_mapGlow;    // 0 off, 1 on
uniform vec4  u_mapColour;  // The light

in vec2 v_uv;
out vec4 fragColor;

const vec3 CASE = vec3(0.075, 0.08, 0.09);

void main()
{
    vec2  full  = u_mapSize + 2.0 * u_mapFrame.x;
    vec2  at    = v_uv * full - 0.5 * full;
    vec2  q     = abs(at) - 0.5 * u_mapSize + u_mapFrame.z;
    float edge  = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - u_mapFrame.z; // Pixels from the edge of the map
    float bezel = u_mapFrame.y;

    // The bezel, with a strip of light along its middle
    float across = (edge - bezel * 0.5) / (bezel * 0.5);
    vec3  body   = CASE * (1.25 - 0.45 * across);
    float strip  = 1.0 - smoothstep(-0.7, 0.7, abs(edge - bezel * 0.5) - 0.5 * u_mapFrame.w);
    body += u_mapColour.rgb * u_mapGlow * 0.30 * exp(-abs(edge - bezel * 0.5) / u_mapFrame.w);
    body  = mix(body, mix(vec3(0.17, 0.18, 0.19), u_mapColour.rgb, u_mapGlow), strip);

    vec3 map = texture(u_tex, (at + 0.5 * u_mapSize) / u_mapSize).rgb;
    map = mix(map, u_mapColour.rgb, 0.22 * u_mapGlow * exp(edge / (0.7 * bezel))); // Some of the light falls on the screen
    vec3 colour = mix(map, body, smoothstep(-0.5, 0.5, edge));

    // And some of it falls outside
    float inside = 1.0 - smoothstep(-0.5, 0.5, edge - bezel);
    float beyond = max(edge - bezel, 0.0), room = u_mapFrame.x - bezel;
    float halo   = 0.55 * u_mapGlow * u_mapGlow * pow(clamp(1.0 - beyond / room, 0.0, 1.0), 2.5);
    float shade  = 0.35 * pow(clamp(1.0 - beyond / (0.5 * room), 0.0, 1.0), 2.0) * (1.0 - u_mapGlow);
    fragColor = mix(vec4(u_mapColour.rgb * step(0.001, halo), max(halo, shade)), vec4(colour, 1.0), inside);
}
