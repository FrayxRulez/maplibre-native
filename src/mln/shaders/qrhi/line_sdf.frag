#version 440
#extension GL_GOOGLE_include_directive : require
#define MLN_GLOBAL_PAINT_PARAMS
#include "common.glsl"

layout(std140, binding = idLineTilePropsUBO) uniform LineSDFTilePropsUBO {
    float sdfgamma;
    float sdf_mix;
} tileProps;

layout(binding = firstSamplerBinding) uniform sampler2D u_image;

layout(location = 0) in vec2 v_width2;
layout(location = 1) in vec2 v_normal;
layout(location = 2) in float v_gamma_scale;
layout(location = 3) in vec4 v_color;
layout(location = 4) in float v_blur;
layout(location = 5) in float v_opacity;
layout(location = 6) in vec2 v_tex_a;
layout(location = 7) in vec2 v_tex_b;
layout(location = 8) in float v_floorwidth;

layout(location = 0) out vec4 fragColor;

void main() {
    float sdfdist_a = texture(u_image, v_tex_a).r;
    float sdfdist_b = texture(u_image, v_tex_b).r;
    float sdfdist = mix(sdfdist_a, sdfdist_b, tileProps.sdf_mix);
    float sdfgamma = tileProps.sdfgamma / v_floorwidth;
    float dash = smoothstep(0.5 - sdfgamma, 0.5 + sdfgamma, sdfdist);

    float alpha = line_alpha(v_normal, v_width2, v_gamma_scale, v_blur, paintParams.pixel_ratio);
    fragColor = v_color * (alpha * dash * v_opacity);
}
