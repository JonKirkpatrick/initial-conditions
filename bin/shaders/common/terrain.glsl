#ifndef COMMON_TERRAIN_GLSL
#define COMMON_TERRAIN_GLSL

// Shared Uniforms
uniform float          u_heightMax;
uniform vec2           u_terrainGridWorldOrigin;
uniform float          u_terrainTileWorldSize;
uniform sampler2DArray u_terrainHeightArray;
uniform sampler2DArray u_terrainRoadArray;
uniform int            u_terrainSliceValid[81];

// Constants matching streamer dimensions
const int kVisibleGridDim = 9;
const int kTileResolution = 256; // core texels per side
const int kTexSide        = 257; // texels per side with apron
const vec2 kGridTexelSize = 1.0 / vec2(float(kVisibleGridDim * kTileResolution));

// -----------------------------------------------------------------------------
// Resolves a full 9x9 grid UV [0, 1] to a 2D array layer (0..80) and local tile UV.
// -----------------------------------------------------------------------------
void resolveTileSample(vec2 gridUV, out int layer, out vec2 texUV)
{
    vec2 tileF   = clamp(gridUV, 0.0, 1.0) * float(kVisibleGridDim);
    ivec2 tileXY = clamp(ivec2(floor(tileF)), ivec2(0), ivec2(kVisibleGridDim - 1));
    layer        = tileXY.y * kVisibleGridDim + tileXY.x;

    vec2 localUV = fract(tileF);
    texUV        = (localUV * float(kTileResolution) + 0.5) / float(kTexSide);
}

// -----------------------------------------------------------------------------
// Converts absolute World XZ positions into full-grid UV [0, 1].
// Returns true if position falls within the active visible subgrid.
// -----------------------------------------------------------------------------
bool worldXZToGridUV(vec2 worldXZ, out vec2 gridUV)
{
    float totalGridWorldSize = float(kVisibleGridDim) * u_terrainTileWorldSize;
    gridUV = (worldXZ - u_terrainGridWorldOrigin) / totalGridWorldSize;
    
    return all(greaterThanEqual(gridUV, vec2(0.0))) && all(lessThan(gridUV, vec2(1.0)));
}

// -----------------------------------------------------------------------------
// Calculates the 2D array slice and texture UV directly from World XZ coordinates.
// Returns layer index, or -1 if out-of-bounds / invalid.
// -----------------------------------------------------------------------------
int calculateTerrainSliceIndex(vec2 worldXZ, out vec2 texUV)
{
    vec2 gridUV;
    if (!worldXZToGridUV(worldXZ, gridUV))
    {
        texUV = vec2(0.0);
        return -1;
    }

    int layer;
    resolveTileSample(gridUV, layer, texUV);
    return layer;
}

// -----------------------------------------------------------------------------
// Terrain height at a full-grid UV, or that of the open sea outside the grid and in unloaded tiles.
// -----------------------------------------------------------------------------
const float NO_DATA_HEIGHT = -100.0; // Must match kNoDataHeight in WorldCoordinates.hpp

float terrainHeight(vec2 gridUV)
{
    if (any(lessThan(gridUV, vec2(0.0))) || any(greaterThanEqual(gridUV, vec2(0.99999))))
    {
        return NO_DATA_HEIGHT;
    }

    int layer; vec2 texUV;
    resolveTileSample(gridUV, layer, texUV);
    if (u_terrainSliceValid[layer] == 0) return NO_DATA_HEIGHT;
    return textureLod(u_terrainHeightArray, vec3(texUV, float(layer)), 0.0).r;
}

// -----------------------------------------------------------------------------
// Surface normal from the height data, so lighting does not depend on the mesh.
// -----------------------------------------------------------------------------
vec3 terrainNormal(vec2 gridUV)
{
    float hL = terrainHeight(gridUV + vec2(-kGridTexelSize.x, 0.0));
    float hR = terrainHeight(gridUV + vec2( kGridTexelSize.x, 0.0));
    float hD = terrainHeight(gridUV + vec2(0.0, -kGridTexelSize.y));
    float hU = terrainHeight(gridUV + vec2(0.0,  kGridTexelSize.y));

    float texelWorldSize = u_terrainTileWorldSize / float(kTileResolution);
    return normalize(vec3(hL - hR, 2.0 * texelWorldSize, hD - hU));
}

#endif // COMMON_TERRAIN_GLSL