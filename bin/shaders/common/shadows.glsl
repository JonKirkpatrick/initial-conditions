// Must match NUM_CASCADES in Scene_IC_Camp.h
const int CASCADES = 5;

uniform mat4  u_lightViewProj[CASCADES];      // from positions relative to the camera
uniform float u_texelWorldSize[CASCADES];     // metres
uniform float u_cascadeSplitDepths[CASCADES]; // metres from the camera to where each cascade ends
uniform sampler2DArrayShadow u_shadowMap;

int selectCascade(vec3 worldPos) {
    // By distance rather than depth, so that turning round does not change it
    float fromCamera = distance(worldPos, u_cameraPos);
    for (int i = 0; i < CASCADES - 1; ++i) {
        if (fromCamera < u_cascadeSplitDepths[i]) return i;
    }
    return CASCADES - 1;
}

// Share of a 5x5 texel area that light reaches, weighted towards its middle. Nine comparisons, each
// blending four texels, do the work of 25. After Ignacio Castano, "Shadow Mapping Summary".
float filterShadow(vec3 shadowUV, int cascade) {
    float size = float(textureSize(u_shadowMap, 0).x);
    vec2  uv   = shadowUV.xy * size;
    vec2  base = floor(uv + 0.5);
    vec2  st   = uv + 0.5 - base;
    base = (base - 0.5) / size;

    vec3 weightX = vec3(4.0 - 3.0 * st.x, 7.0, 1.0 + 3.0 * st.x);
    vec3 weightY = vec3(4.0 - 3.0 * st.y, 7.0, 1.0 + 3.0 * st.y);
    vec3 offsetX = vec3((3.0 - 2.0 * st.x) / weightX.x - 2.0, (3.0 + st.x) / 7.0, st.x / weightX.z + 2.0) / size;
    vec3 offsetY = vec3((3.0 - 2.0 * st.y) / weightY.x - 2.0, (3.0 + st.y) / 7.0, st.y / weightY.z + 2.0) / size;

    float sum = 0.0;
    for (int y = 0; y < 3; ++y) {
        for (int x = 0; x < 3; ++x) {
            vec2 at = base + vec2(offsetX[x], offsetY[y]);
            sum += weightX[x] * weightY[y] * texture(u_shadowMap, vec4(at, float(cascade), shadowUV.z));
        }
    }
    return sum / 144.0;
}

float sampleCascade(vec3 fromCamera, vec3 normal, vec3 sunDir, int cascade) {
    // Start a little off the surface, or it would shade itself. The more it slants away from the
    // sun, the more its depth changes within the filter's reach. Going by the size of a texel
    // keeps shadows touching what casts them
    const float FILTER_REACH = 3.0;  // texels
    const float ROUGHNESS    = 0.02; // metres by which the shape that is seen and the one that casts may differ
    float NdotL = dot(normal, sunDir);
    float slant = sqrt(max(1.0 - NdotL * NdotL, 0.0));
    float texel = u_texelWorldSize[cascade];
    vec3 start  = fromCamera + normal * (texel * FILTER_REACH * slant) + sunDir * (texel + ROUGHNESS);

    vec3 shadowUV = (u_lightViewProj[cascade] * vec4(start, 1.0)).xyz * 0.5 + 0.5;
    if (any(lessThan(shadowUV, vec3(0.0))) || any(greaterThan(shadowUV, vec3(1.0)))) return 1.0;
    return filterShadow(shadowUV, cascade);
}

// How much sunlight reaches a point: 0 in shadow, 1 in the open.
float computeShadow(vec3 worldPos, vec3 normal, vec3 sunDir, int cascade) {
    if (dot(normal, sunDir) <= 0.0) return 0.0; // Faces away from the sun

    vec3  fromCamera = worldPos - u_cameraPos;
    float light      = sampleCascade(fromCamera, normal, sunDir, cascade);
    if (cascade == CASCADES - 1) return light;

    // Fade into the next cascade, so that the change in sharpness does not show as a line
    const float FADE_SHARE = 0.2; // of the cascade's length
    float end  = u_cascadeSplitDepths[cascade];
    float fade = smoothstep(end * (1.0 - FADE_SHARE), end, length(fromCamera));
    if (fade > 0.0) light = mix(light, sampleCascade(fromCamera, normal, sunDir, cascade + 1), fade);
    return light;
}
