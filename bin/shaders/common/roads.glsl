#ifndef COMMON_ROADS_GLSL
#define COMMON_ROADS_GLSL

// For fragment shaders, after common/terrain.glsl
uniform sampler2DArray u_terrainRoadArray;

// -----------------------------------------------------------------------------
// The nearest road: metres to its edge, negative on it, and how paved it is from 0 to 1.
// Its tiles stay in one layer, see getOrUploadRoadArrayTexture in TerrainStreamer.h.
// -----------------------------------------------------------------------------
const float ROAD_SIDE = 513.0, ROAD_RANGE = 8.0; // Must match Roads.h

vec2 roadAt(vec2 worldXZ)
{
    vec2 dx = dFdx(worldXZ), dy = dFdy(worldXZ); // Those of the texture jump from tile to tile
    vec2 gridUV;
    if (!worldXZToGridUV(worldXZ, gridUV)) return vec2(ROAD_RANGE, 0.0);

    int layer; vec2 texUV;
    resolveTileSample(gridUV, layer, texUV);
    if (u_terrainSliceValid[layer] == 0) return vec2(ROAD_RANGE, 0.0);

    float metresToUV = (ROAD_SIDE - 1.0) / ROAD_SIDE / u_terrainTileWorldSize;
    vec2  tile  = u_terrainGridWorldOrigin / u_terrainTileWorldSize + vec2(layer % kVisibleGridDim, layer / kVisibleGridDim);
    vec2  local = worldXZ - floor(tile + 0.5) * u_terrainTileWorldSize;
    vec2  home  = mod(floor(tile + 0.5), float(kVisibleGridDim));
    vec2  texel = textureGrad(u_terrainRoadArray, vec3(local * metresToUV + 0.5 / ROAD_SIDE, home.y * float(kVisibleGridDim) + home.x),
                              dx * metresToUV, dy * metresToUV).rg;
    return vec2((texel.r * 2.0 - 1.0) * ROAD_RANGE, texel.g);
}

#endif // COMMON_ROADS_GLSL
