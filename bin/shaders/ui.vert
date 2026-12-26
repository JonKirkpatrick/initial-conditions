#version 410 core
// ui.vert - 2D menu and HUD geometry, in pixels with the origin at the top left.
layout(location = X) in vec2 a_pos;
layout(location = X) in vec2 a_texel;
layout(location = X) in vec4 a_color;

uniform vec2 u_targetSize;

out vec2 v_texel;
out vec4 v_color;

void main() {
    vec2 ndc    = a_pos / u_targetSize * 2.0 - 1.0;
    v_texel     = a_texel;
    v_color     = a_color;
    gl_Position = vec4(ndc.x, -ndc.y, 0.0, 1.0);
}
