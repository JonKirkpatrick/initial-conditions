#version 410 core
// ui.frag - untextured geometry samples a 1x1 white texture.
in vec2 v_texel;
in vec4 v_color;

uniform sampler2D u_tex;

out vec4 fragColor;

void main() {
    fragColor = texture(u_tex, v_texel / vec2(textureSize(u_tex, 0))) * v_color;
}
