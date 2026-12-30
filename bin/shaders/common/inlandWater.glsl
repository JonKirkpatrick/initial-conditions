#ifndef COMMON_INLAND_WATER_GLSL
#define COMMON_INLAND_WATER_GLSL

// Needs common/terrain.glsl
uniform sampler2DArray u_terrainWaterArray;

const float NO_WATER = -1000.0; // Must match kNoWater in TerrainStreamer.h

// -----------------------------------------------------------------------------
// Height of the lake or river at a place. It goes on a little below the banks, and further away it is far down.
// Its tiles stay in one layer, see getOrUploadRoadArrayTexture in TerrainStreamer.h.
// -----------------------------------------------------------------------------
float inlandWater(vec2 worldXZ)
{
    vec2 gridUV;
    if (!worldXZToGridUV(worldXZ, gridUV)) return NO_WATER;

    int layer; vec2 texUV;
    resolveTileSample(gridUV, layer, texUV);
    if (u_terrainSliceValid[layer] == 0) return NO_WATER;

    vec2 tile = u_terrainGridWorldOrigin / u_terrainTileWorldSize + vec2(layer % kVisibleGridDim, layer / kVisibleGridDim);
    vec2 home = mod(floor(tile + 0.5), float(kVisibleGridDim));
    return textureLod(u_terrainWaterArray, vec3(texUV, home.y * float(kVisibleGridDim) + home.x), 0.0).r;
}

#endif // COMMON_INLAND_WATER_GLSL
