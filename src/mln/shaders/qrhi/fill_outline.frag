#version 440

layout(location = 0) in vec4 v_color;
layout(location = 1) in float v_opacity;

layout(location = 0) out vec4 fragColor;

void main() {
    fragColor = v_color * v_opacity;
}
