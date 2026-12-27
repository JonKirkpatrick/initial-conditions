#ifndef LIGHT_DIRECTION_GLSL
#define LIGHT_DIRECTION_GLSL

// Direction in which light travels through a shadow map, which is where its depth grows. The sun
// in the sky keeps moving while the shadows wait for their next update, so u_sunDir may differ.
vec3 lightDirection(mat4 lightViewProj)
{
    return normalize(vec3(lightViewProj[0][2], lightViewProj[1][2], lightViewProj[2][2]));
}

#endif // LIGHT_DIRECTION_GLSL
