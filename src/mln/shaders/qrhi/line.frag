#version 440
#extension GL_GOOGLE_include_directive : require
#define MLN_GLOBAL_PAINT_PARAMS
#include "common.glsl"

layout(location = 0) in vec2 v_width2;
layout(location = 1) in vec2 v_normal;
layout(location = 2) in float v_gamma_scale;
layout(location = 3) in vec4 v_color;
layout(location = 4) in float v_blur;
layout(location = 5) in float v_opacity;

layout(location = 0) out vec4 fragColor;

void main() {
    float alpha = line_alpha(v_normal, v_width2, v_gamma_scale, v_blur, paintParams.pixel_ratio);
    fragColor = v_color * (alpha * v_opacity);
}
