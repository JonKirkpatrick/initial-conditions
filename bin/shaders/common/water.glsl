#ifndef WATER_GLSL
#define WATER_GLSL

#ifdef COMMON_TERRAIN_GLSL // Only the sea itself needs its waves

// ================== WAVES ==================
// WaterSurface.cpp works these out from the wind. Their phase is counted from a point near the
// camera, which keeps it precise anywhere in the world

const int WAVES = 14; // Must match WaterSurface.h

uniform vec4  u_waves[WAVES]; // xy = direction times radians per metre, z = height, w = phase at u_waveOrigin
uniform vec2  u_waveOrigin;
uniform float u_seaLevel;

float wavePhase(int i, vec2 xz)
{
    return dot(u_waves[i].xy, xz - u_waveOrigin) + u_waves[i].w;
}

// ================== SHORE ==================

// Metres of still water at a place. The height data knows nothing below the real sea, so away from
// the coast this is always the same few metres
float seaDepth(vec2 xz)
{
    vec2 gridUV;
    return u_seaLevel - (worldXZToGridUV(xz, gridUV) ? terrainHeight(gridUV) : 0.0);
}

// Must match WaterSurface::surfaceAt, which orbs float on.
// Share of their height that waves keep. That few metres counts as the open sea
float shoreShelter(float depth)
{
    return mix(0.3, 1.0, smoothstep(0.0, u_seaLevel * 0.95, depth));
}

// ================== WAVES THAT RUN UP THE SHORE ==================
// Near land, the long waves hand over to these. They follow the distance to the shore, so their
// crests lie along it, and they slow down and bunch up as it gets shallow. Must match
// WaterSurface.cpp, which orbs float on

uniform sampler2D u_shoreMap;  // xy = rise of the distance to the shore, z = that distance, w = exposure
uniform vec3      u_shoreArea; // xy = where the map starts, z = share of it per metre
uniform vec3      u_shoreWave; // x = phase, y = phase of the sets, z = height in the open

const float SHORE_OMEGA = 0.9666; // Radians per second: one wave every 6.5 seconds
const float SHORE_SLOPE = 0.13;   // Metres that the sea gets deeper per metre from the shore, as the waves feel it
const float SHORE_SHELF = 34.6;   // Metres from the shore where that ends

struct ShoreWave {
    float height;   // Of the water here, above the sea level
    vec2  slope;
    float steepest; // Radians per metre from the shore
    float breaking; // 0 to 1
    float sinceCrest; // Share of a wave that has gone by since the last crest
};

// Share of the open sea's long waves that has turned into these
float shoreShare(float away)
{
    return 1.0 - smoothstep(45.0, 140.0, away);
}

// What that leaves of a wave of the open sea
float openShare(float away, float waveLength)
{
    return 1.0 - 0.85 * shoreShare(away) * smoothstep(8.0, 20.0, waveLength);
}

vec4 shoreAt(vec2 xz)
{
    return textureLod(u_shoreMap, (xz - u_shoreArea.xy) * u_shoreArea.z, 0.0);
}

ShoreWave shoreWave(vec4 shore, vec2 xz, float depth)
{
    ShoreWave wave = ShoreWave(0.0, vec2(0.0), 0.0, 0.0, 0.0);
    float lone  = clamp(dot(shore.xy, shore.xy), 0.0, 1.0); // Less between two shores
    float size  = u_shoreWave.z * shoreShare(shore.z) * shore.w * lone;
    if (size < 0.002) return wave;

    float away  = max(shore.z, 0.0) + 1.0;
    float felt  = min(away, SHORE_SHELF);
    wave.steepest = SHORE_OMEGA / sqrt(9.81 * SHORE_SLOPE * felt);

    float bends = 1.1 * sin(0.011 * xz.x + 0.3) + 0.9 * sin(0.017 * xz.y + 1.0) + 0.5 * sin(0.041 * (xz.x + xz.y));
    float phase = u_shoreWave.x + 2.0 * SHORE_OMEGA * sqrt(felt / (9.81 * SHORE_SLOPE))
                + (away - felt) * wave.steepest + bends;
    size *= 0.75 + 0.25 * sin(0.021 * xz.x - 0.014 * xz.y + u_shoreWave.y); // They come in sets

    // They grow as they slow down, until they are too tall for the depth and spill over
    float grown = size * pow(SHORE_SHELF / felt, 0.25);
    float most  = 0.28 * max(depth, 0.0) + 0.03;
    float near  = 1.0 - smoothstep(8.0, 45.0, shore.z);
    wave.breaking = smoothstep(0.8, 1.3, grown / most) * smoothstep(-0.2, 0.3, depth);
    float tall  = 2.0 * min(grown, most);

    // Crests get narrow and lean forwards
    float lean  = 0.6 * near;
    float power = 1.0 + 1.5 * near;
    float angle = phase + lean * sin(phase);
    float rise  = max(0.5 + 0.5 * sin(angle), 0.0001);
    float crest = pow(rise, power);
    float change = power * crest / rise * 0.5 * cos(angle) * (1.0 + lean * cos(phase)); // Per radian
    wave.height = tall * (crest - mix(0.5, 0.34, near));
    wave.slope  = shore.xy * (tall * change * wave.steepest);
    wave.sinceCrest = fract((angle - 1.5707963) / 6.2831853);
    return wave;
}

#endif // COMMON_TERRAIN_GLSL

// ================== REFLECTED SKY ==================
// The whole sky above the camera in one round picture, straight up in the middle and the horizon
// around the edge

const float SKY_MAP_REACH = 1.1; // The horizon lies this much inside the edge

vec3 skyMapDirection(vec2 ndc)
{
    vec2  p = ndc * SKY_MAP_REACH;
    float r = dot(p, p);
    // Outside the horizon the sky is mirrored, so that blurring the map brings in nothing dark
    return vec3(2.0 * p.x, abs(1.0 - r), 2.0 * p.y) / (1.0 + r);
}

vec2 skyMapPlace(vec3 direction)
{
    return direction.xz / (1.0 + direction.y) / SKY_MAP_REACH * 0.5 + 0.5;
}

#endif // WATER_GLSL
