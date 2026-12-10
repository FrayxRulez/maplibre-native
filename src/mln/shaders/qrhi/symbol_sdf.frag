#version 440
#extension GL_GOOGLE_include_directive : require
#define MLN_GLOBAL_PAINT_PARAMS
#include "common.glsl"

layout(std140, binding = idSymbolTilePropsUBO) uniform SymbolTilePropsUBO {
    int is_text;
    int is_halo;
    float gamma_scale;
} tileProps;

layout(binding = firstSamplerBinding) uniform sampler2D u_texture;

layout(location = 0) in vec2 v_tex;
layout(location = 1) in vec3 v_data;
layout(location = 2) in vec4 v_color;
layout(location = 3) in float v_opacity;
layout(location = 4) in float v_halo_width;
layout(location = 5) in float v_halo_blur;

layout(location = 0) out vec4 fragColor;

void main() {
    float EDGE_GAMMA = 0.105 / paintParams.pixel_ratio;

    float gamma_scale = v_data.x;
    float size = v_data.y;
    float fade_opacity = v_data.z;
    float fontScale = tileProps.is_text != 0 ? size / 24.0 : size;

    bool is_halo = tileProps.is_halo != 0;
    float gamma = EDGE_GAMMA / (fontScale * tileProps.gamma_scale);
    float inner_edge = (256.0 - 64.0) / 256.0;
    if (is_halo) {
        gamma = (v_halo_blur * 1.19 / SDF_PX + EDGE_GAMMA) / (fontScale * tileProps.gamma_scale);
        inner_edge = inner_edge + gamma * gamma_scale;
    }

    float dist = texture(u_texture, v_tex).r;
    float gamma_scaled = gamma * gamma_scale;
    float alpha = smoothstep(inner_edge - gamma_scaled, inner_edge + gamma_scaled, dist);
    if (is_halo) {
        float halo_edge = (6.0 - v_halo_width / fontScale) / SDF_PX;
        alpha = min(smoothstep(halo_edge - gamma_scaled, halo_edge + gamma_scaled, dist), 1.0 - alpha);
    }

    fragColor = v_color * (alpha * v_opacity * fade_opacity);
}
