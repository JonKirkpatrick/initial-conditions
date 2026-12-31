#ifndef COMMON_COVER_GLSL
#define COMMON_COVER_GLSL

// Needs common/terrain.glsl
uniform usampler2DArray u_terrainCoverArray;

const int COVERS = 13; // Must match Cover in Cover.h
uniform vec4 u_coverLooks[COVERS]; // rgb = tint of the grass, a = share of gravel. See bin/cover.json

// -----------------------------------------------------------------------------
// The looks of what covers the land at a place.
// Its tiles stay in one layer, see getOrUploadRoadArrayTexture in TerrainStreamer.h.
// -----------------------------------------------------------------------------
vec4 coverLooksAt(vec2 p)
{
    vec2 gridUV;
    if (!worldXZToGridUV(p, gridUV)) return u_coverLooks[0];
    int layer; vec2 texUV;
    resolveTileSample(gridUV, layer, texUV);
    if (u_terrainSliceValid[layer] == 0) return u_coverLooks[0];
    vec2 tile = u_terrainGridWorldOrigin / u_terrainTileWorldSize + vec2(layer % kVisibleGridDim, layer / kVisibleGridDim);
    vec2 home = mod(floor(tile + 0.5), float(kVisibleGridDim));

    // Numbers cannot be blended, but what they stand for can
    vec2  size  = vec2(textureSize(u_terrainCoverArray, 0).xy);
    vec2  at    = texUV * size - 0.5;
    ivec2 first = clamp(ivec2(floor(at)), ivec2(0), ivec2(size) - 2);
    vec2  t     = clamp(at - vec2(first), 0.0, 1.0);
    int   place = int(home.y) * kVisibleGridDim + int(home.x);
    #define LOOKS(X, Y) u_coverLooks[min(int(texelFetch(u_terrainCoverArray, ivec3(first + ivec2(X, Y), place), 0).r), COVERS - 1)]
    return mix(mix(LOOKS(0, 0), LOOKS(1, 0), t.x), mix(LOOKS(0, 1), LOOKS(1, 1), t.x), t.y);
    #undef LOOKS
}

// The same with edges that waver, since nobody maps them to the metre.
vec4 coverLooks(vec2 worldXZ)
{
    vec2 p = worldXZ;
    p += 5.0 * vec2(sin(p.y * 0.083 + 1.7 * sin(p.x * 0.031)), sin(p.x * 0.077 + 1.9 * sin(p.y * 0.037)));
    p += 1.6 * vec2(sin(p.y * 0.41 + p.x * 0.13), sin(p.x * 0.37 - p.y * 0.17));
    return coverLooksAt(p);
}

#endif // COMMON_COVER_GLSL
