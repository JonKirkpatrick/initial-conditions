// ==============================================================================
// == Camera Data Uniform Buffer Block & Global Aliases ========================
// ==============================================================================

layout (std140) uniform CameraData {
    mat4 u_view;
    mat4 u_proj;
    mat4 u_viewProj;
    mat4 u_invViewProj;
    
    vec3 u_cameraPos;
    float u_fovY;
    
    vec3 u_cameraForward;
    float aspectRatio;
    
    vec3 u_cameraRight;
    float u_cameraHeight;
    
    vec3 u_cameraUp;
    float u_farPlane;
    
    vec2 u_viewportSize;
    float u_nearPlane;
    float cameraData_padding;
};

// Goes by the way from the camera. World coordinates run into thousands of metres, and multiplying
// those by u_viewProj loses enough precision to speckle distant hills with false shadows
vec4 worldToClip(vec3 worldPos)
{
    return u_proj * vec4(mat3(u_view) * (worldPos - u_cameraPos), 1.0);
}
