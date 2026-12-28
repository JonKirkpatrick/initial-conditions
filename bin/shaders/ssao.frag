#version 410 core
#include "ubos/camera.glsl"
#include "common/gBuffer.glsl"
#include "common/optics.glsl"

// Drawn at half size: how open the surface is, and how far away, for ssao_blur.frag
out vec2 FragColor;

// ==============================================================================
// == Texture Samplers ==========================================================
// ==============================================================================
uniform sampler2D u_texNoise;

// ==============================================================================
// == Remaining Loose Uniforms ==================================================
// ==============================================================================
uniform float u_radius;     
uniform float u_bias;       
uniform int   u_sampleCount;
uniform vec3  u_samples[64];

vec3 getPositionInViewSpace(vec2 uv) {
    float depth = texture(u_gDepth, uv).r;
    
    // 1. Get standard linear view-space depth (Z)
    float linearDepth = linearizeDepth(depth, u_nearPlane, u_farPlane);
    
    // 2. Reconstruct X and Y directly from the Projection Matrix components
    // This turns screen UVs into a pristine View-Space Ray completely independent of world rotation!
    float x = (uv.x * 2.0 - 1.0) / u_proj[0][0];
    float y = (uv.y * 2.0 - 1.0) / u_proj[1][1];
    
    // Remember: In OpenGL view space, objects in front of the camera have negative Z,
    // so we multiply our projection scalars by the linear depth distance.
    return vec3(x * linearDepth, y * linearDepth, -linearDepth);
}

void main() {
    // One pixel of the full picture stands for each 2x2
    ivec2 pixel = ivec2(gl_FragCoord.xy) * 2;
    if (texelFetch(u_gDepth, pixel, 0).r == 1.0) { // Sky
        FragColor = vec2(1.0, u_farPlane);
        return;
    }

    // Current pixel position (Guaranteed to be camera-rotation stable!)
    vec3 fragPos = getPositionInViewSpace((vec2(pixel) + 0.5) / vec2(textureSize(u_gDepth, 0)));
    
    // Fetch and transform World Normals into View Space
    vec3 worldNormal = normalize(texelFetch(u_gNormal, pixel, 0).xyz);
    vec3 normal      = normalize(mat3(u_view) * worldNormal);

    // Tangent-Bitangent-Normal rotation kernel matrix
    vec3 randomVec = normalize(texelFetch(u_texNoise, ivec2(gl_FragCoord.xy) & 3, 0).xyz);
    vec3 tangent   = normalize(randomVec - normal * dot(randomVec, normal));
    vec3 bitangent = cross(normal, tangent);
    mat3 TBN       = mat3(tangent, bitangent, normal);

    float occlusion = 0.0;
    for(int i = 0; i < u_sampleCount; ++i) {
        vec3 samplePos = TBN * u_samples[i]; 
        samplePos = fragPos + samplePos * u_radius; 
        
        // Project sample space back to screen coordinates
        vec4 offset = vec4(samplePos, 1.0);
        offset      = u_proj * offset;    
        offset.xyz /= offset.w;               
        offset.xyz  = offset.xyz * 0.5 + 0.5; 
        
        // Sample actual geometry at this offset point
        vec3 sampleActualPos = getPositionInViewSpace(offset.xy);
        
        // Scale-invariant dynamic range check to handle outdoor distances smoothly
        float depthDelta = abs(fragPos.z - sampleActualPos.z);
        float dynamicDistanceThreshold = u_radius * max(1.0, -fragPos.z * 0.05); 
        float rangeCheck = smoothstep(0.0, 1.0, dynamicDistanceThreshold / depthDelta);
        
        // Check depth delta occlusion
        occlusion += (sampleActualPos.z >= samplePos.z + u_bias ? 1.0 : 0.0) * rangeCheck;           
    }
    float samples = float(u_sampleCount);
    occlusion = 1.0 - (occlusion / samples);
    FragColor = vec2(occlusion, -fragPos.z);
}
