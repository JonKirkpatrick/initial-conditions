// ==============================================================================
// == Environment Data Uniform Buffer Block & Global Aliases ====================
// ==============================================================================

layout (std140) uniform EnvironmentData {
    vec4  u_sunColor;
    vec3  u_sunDir;
    float u_ambientStrength;
    vec3  u_moonDir;
    float u_skyExposure;
    vec2  u_windDirection;
    float u_windSpeed;
    float u_sunVisible;     // Share of the sun's disc that the moon leaves uncovered
    vec3  u_moonNorth;      // The top of the moon's image points this way
    float u_daylight;       // How bright a solar eclipse leaves the day: 1 without one
    vec3  u_earthShadow;    // From the moon to the middle of Earth's shadow, in moon radii
    float u_umbraRadius;    // Full shadow, in moon radii
    float u_penumbraRadius; // Partial shadow around it, in moon radii
    float u_sunDiscRadius;  // In moon radii
    float u_sunMoonNear;    // 0 on most days, 1 around a solar eclipse
    float u_cloudCover;     // Share of the sky that clouds fill
    vec2  u_cloudOffset;    // How far the wind has carried them, in metres
    vec2  u_cloudShadowCentre; // Middle of their shadow map, at sea level
    float u_cloudRise;      // How far their billows have risen, in metres
    float u_windFlutter;    // Phase of the small trembling of plants
    vec2  u_gustOffset;     // How far the wind has carried its gusts over the ground, in metres
};