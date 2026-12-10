#pragma once

#include <mln/shaders/d3d11/shader_program.hpp>
#include <mln/shaders/shader_defines.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/shaders/symbol_layer_ubo.hpp>

namespace mln {
namespace shaders {

// Ported from the per-vertex GL shaders: D3D11 builds with MLN_USE_SYMBOL_INSTANCING off, so the symbol layer
// hands over one vertex per quad corner rather than the instanced buffers Metal and Vulkan read.
constexpr auto symbolShaderPrelude = R"(
#define SDF_PX 8.0

struct SymbolDrawableUBO {
    float4x4 mat;
    float4x4 label_plane_matrix;
    float4x4 coord_matrix;

    float2 texsize;
    float2 texsize_icon;

    int is_text_prop;
    int rotate_symbol;
    int pitch_with_map;
    int is_size_zoom_constant;
    int is_size_feature_constant;
    int is_offset;

    float size_interp;
    float size;

    float fill_color_t;
    float halo_color_t;
    float opacity_t;
    float halo_width_t;
    float halo_blur_t;

    int is_along_line;
    int is_variable_anchor;
    float pitched_scale;
    float2 translation;
    float pad1;
    float pad2;
};
cbuffer SymbolDrawable : CBUFFER(idSymbolDrawableUBO) { SymbolDrawableUBO drawable; };

struct SymbolTilePropsUBO {
    int is_text;
    int is_halo;
    float gamma_scale;
    float pad1;
};
cbuffer SymbolTileProps : CBUFFER(idSymbolTilePropsUBO) { SymbolTilePropsUBO tileProps; };

struct SymbolEvaluatedPropsUBO {
    float4 text_fill_color;
    float4 text_halo_color;
    float text_opacity;
    float text_halo_width;
    float text_halo_blur;
    float pad1;
    float4 icon_fill_color;
    float4 icon_halo_color;
    float icon_opacity;
    float icon_halo_width;
    float icon_halo_blur;
    float pad2;
};
cbuffer SymbolEvaluatedProps : CBUFFER(idSymbolEvaluatedPropsUBO) { SymbolEvaluatedPropsUBO props; };

float symbol_size(const float2 a_size, const float camera_to_anchor_distance) {
    const float a_size_min = floor(a_size[0] * 0.5);
    float size;
    if (!drawable.is_size_zoom_constant && !drawable.is_size_feature_constant) {
        size = lerp(a_size_min, a_size[1], drawable.size_interp) / 128.0;
    } else if (drawable.is_size_zoom_constant && !drawable.is_size_feature_constant) {
        size = a_size_min / 128.0;
    } else {
        size = drawable.size;
    }

    // Pitched labels are laid out in pitched space, which shrinks distant ones; unpitched labels are laid out in
    // viewport space, which grows them relative to the features around them. Either way, counteract part of it.
    const float distance_ratio = drawable.pitch_with_map
        ? camera_to_anchor_distance / paintParams.camera_to_center_distance
        : paintParams.camera_to_center_distance / camera_to_anchor_distance;
    // The lower bound of 0 prevents oversized near-field symbols in pitched or overzoomed tiles.
    const float perspective_ratio = clamp(0.5 + 0.5 * distance_ratio, 0.0, 4.0);

    if (!drawable.is_offset) {
        size *= perspective_ratio;
    }
    return size;
}

float symbol_rotation(const float2 a_pos, const float4 projectedPoint) {
    if (!drawable.rotate_symbol) {
        return 0.0;
    }
    // Point labels with map rotation alignment are horizontal in tile units: project a short horizontal line
    // from tile space and measure its angle.
    const float4 offsetProjectedPoint = projectTileWithElevation(a_pos + float2(1, 0), 0.0);
    const float2 a = projectedPoint.xy / projectedPoint.w;
    const float2 b = offsetProjectedPoint.xy / offsetProjectedPoint.w;
    return atan2((b.y - a.y) / paintParams.aspect_ratio, b.x - a.x);
}

// Labels laid out on the screen keep clip Z 0, out of the horizon plane's reach, so the ones behind the planet are
// hidden here.
bool symbol_hidden(const float4 projectedPoint) {
#if defined(PROJECTION_GLOBE)
    return !drawable.pitch_with_map && projectedPoint.z > projectedPoint.w;
#else
    return false;
#endif
}

float4 symbol_position(const float3 a_projected_pos, const float angle, const float2 offset, const float4 projectedPoint) {
    if (symbol_hidden(projectedPoint)) {
        return float4(-2.0, -2.0, -2.0, 1.0);
    }

    // GLSL's mat2(c, -s, s, c) fills columns and HLSL's float2x2 fills rows, so the product is written out.
    const float s = sin(angle);
    const float c = cos(angle);
    const float2 rotated = float2(c * offset.x + s * offset.y, -s * offset.x + c * offset.y);
    float4 projected_pos;
    if (drawable.is_along_line || drawable.is_variable_anchor) {
        projected_pos = float4(a_projected_pos.xy, 0.0, 1.0);
    } else if (drawable.pitch_with_map) {
        projected_pos = mul(drawable.label_plane_matrix, float4(a_projected_pos.xy + drawable.translation, 0.0, 1.0));
    } else {
        projected_pos = mul(drawable.label_plane_matrix,
                            projectTileWithElevation(a_projected_pos.xy + drawable.translation, 0.0));
    }
    const float2 anchor = projected_pos.xy / projected_pos.w;
    const float z = drawable.pitch_with_map ? projected_pos.z / projected_pos.w : 0.0;

    float scaling = 1.0;
#if defined(PROJECTION_GLOBE)
    if (drawable.pitch_with_map) {
        const float tile_y = mul(drawable.coord_matrix, float4(anchor, z, 1.0)).y;
        scaling = lerp(1.0, drawable.pitched_scale / circumferenceRatioAtTileY(tile_y), projection.transition);
    }
#endif

    float4 position = mul(drawable.coord_matrix, float4(anchor + rotated * scaling, z, 1.0));
    if (drawable.pitch_with_map) {
        position = projectTileWithElevation(position.xy, position.z);
    }
    return position;
}

float symbol_fade_opacity(const float a_fade_opacity) {
    const float2 fade_opacity = unpack_opacity(a_fade_opacity);
    const float fade_change = fade_opacity[1] > 0.5 ? paintParams.symbol_fade_change : -paintParams.symbol_fade_change;
    return max(0.0, min(1.0, fade_opacity[0] + fade_change));
}

float symbol_sdf_alpha(const float dist, const float fontScale, const float gamma_scale,
                       const float halo_width, const float halo_blur) {
    const float EDGE_GAMMA = 0.105 / paintParams.pixel_ratio;
    float gamma = EDGE_GAMMA / (fontScale * tileProps.gamma_scale);
    float inner_edge = (256.0 - 64.0) / 256.0;
    if (tileProps.is_halo) {
        gamma = (halo_blur * 1.19 / SDF_PX + EDGE_GAMMA) / (fontScale * tileProps.gamma_scale);
        inner_edge = inner_edge + gamma * gamma_scale;
    }

    const float gamma_scaled = gamma * gamma_scale;
    float alpha = smoothstep(inner_edge - gamma_scaled, inner_edge + gamma_scaled, dist);
    if (tileProps.is_halo) {
        // The inside of the halo stays clear too, in case the fill is translucent.
        const float halo_edge = (6.0 - halo_width / fontScale) / SDF_PX;
        alpha = min(smoothstep(halo_edge - gamma_scaled, halo_edge + gamma_scaled, dist), 1.0 - alpha);
    }
    return alpha;
}
)";

template <>
struct ShaderSource<BuiltIn::SymbolIconShader, gfx::Backend::Type::D3D11> {
    static constexpr auto name = "SymbolIconShader";

    static constexpr std::array<AttributeInfo, 6> attributes{
        AttributeInfo{0, gfx::AttributeDataType::Short4, idSymbolPosOffsetAttribute},
        AttributeInfo{1, gfx::AttributeDataType::UShort4, idSymbolDataAttribute},
        AttributeInfo{2, gfx::AttributeDataType::Short4, idSymbolPixelOffsetAttribute},
        AttributeInfo{3, gfx::AttributeDataType::Float3, idSymbolProjectedPosAttribute},
        AttributeInfo{4, gfx::AttributeDataType::Float, idSymbolFadeOpacityAttribute},
        AttributeInfo{5, gfx::AttributeDataType::Float2, idSymbolOpacityAttribute},
    };
    static constexpr std::array<TextureInfo, 1> textures{
        TextureInfo{0, idSymbolImageTexture},
    };

    static constexpr auto prelude = symbolShaderPrelude;
    static constexpr auto source = R"(
struct VertexStage {
    int4 pos_offset : A0;
    uint4 data : A1;
    int4 pixeloffset : A2;
    float3 projected_pos : A3;
    float fade_opacity : A4;
#if !defined(HAS_UNIFORM_u_opacity)
    float2 opacity : A5;
#endif
};

struct FragmentStage {
    float4 position : SV_Position;
    float2 tex : TEXCOORD0;
    float fade_opacity : TEXCOORD1;
#if !defined(HAS_UNIFORM_u_opacity)
    float opacity : TEXCOORD2;
#endif
};

Texture2D image : register(t0);
SamplerState image_sampler : register(s0);

FragmentStage vertexMain(VertexStage input) {
    const float2 a_pos = float2(input.pos_offset.xy) + drawable.translation;
    const float2 a_offset = float2(input.pos_offset.zw);
    const float2 a_tex = float2(input.data.xy);
    const float2 a_size = float2(input.data.zw);
    const float2 a_pxoffset = float2(input.pixeloffset.xy);
    const float2 a_minFontScale = float2(input.pixeloffset.zw) / 256.0;

    const float4 projectedPoint = projectTileWithElevation(a_pos, 0.0);
    const float size = symbol_size(a_size, projectedPoint.w);
    const float fontScale = drawable.is_text_prop ? size / 24.0 : size;
    const float angle = -input.projected_pos[2] + symbol_rotation(a_pos, projectedPoint);
    const float2 offset = a_offset / 32.0 * max(a_minFontScale, fontScale) + a_pxoffset / 16.0;

    FragmentStage output;
    output.position = symbol_position(input.projected_pos, angle, offset, projectedPoint);
    output.tex = a_tex / drawable.texsize;
    output.fade_opacity = symbol_fade_opacity(input.fade_opacity);
#if !defined(HAS_UNIFORM_u_opacity)
    output.opacity = unpack_mix_float(input.opacity, drawable.opacity_t);
#endif
    return output;
}

float4 fragmentMain(FragmentStage input) : SV_Target {
#if defined(OVERDRAW_INSPECTOR)
    return float4(1, 1, 1, 1);
#endif

#if defined(HAS_UNIFORM_u_opacity)
    const float opacity = tileProps.is_text ? props.text_opacity : props.icon_opacity;
#else
    const float opacity = input.opacity;
#endif

    return image.Sample(image_sampler, input.tex) * (opacity * input.fade_opacity);
}
)";
};

template <>
struct ShaderSource<BuiltIn::SymbolSDFShader, gfx::Backend::Type::D3D11> {
    static constexpr auto name = "SymbolSDFShader";

    static constexpr std::array<AttributeInfo, 10> attributes{
        AttributeInfo{0, gfx::AttributeDataType::Short4, idSymbolPosOffsetAttribute},
        AttributeInfo{1, gfx::AttributeDataType::UShort4, idSymbolDataAttribute},
        AttributeInfo{2, gfx::AttributeDataType::Short4, idSymbolPixelOffsetAttribute},
        AttributeInfo{3, gfx::AttributeDataType::Float3, idSymbolProjectedPosAttribute},
        AttributeInfo{4, gfx::AttributeDataType::Float, idSymbolFadeOpacityAttribute},
        AttributeInfo{5, gfx::AttributeDataType::Float2, idSymbolOpacityAttribute},
        AttributeInfo{6, gfx::AttributeDataType::Float4, idSymbolColorAttribute},
        AttributeInfo{7, gfx::AttributeDataType::Float4, idSymbolHaloColorAttribute},
        AttributeInfo{8, gfx::AttributeDataType::Float2, idSymbolHaloWidthAttribute},
        AttributeInfo{9, gfx::AttributeDataType::Float2, idSymbolHaloBlurAttribute},
    };
    static constexpr std::array<TextureInfo, 1> textures{
        TextureInfo{0, idSymbolImageTexture},
    };

    static constexpr auto prelude = symbolShaderPrelude;
    static constexpr auto source = R"(
struct VertexStage {
    int4 pos_offset : A0;
    uint4 data : A1;
    int4 pixeloffset : A2;
    float3 projected_pos : A3;
    float fade_opacity : A4;
#if !defined(HAS_UNIFORM_u_opacity)
    float2 opacity : A5;
#endif
#if !defined(HAS_UNIFORM_u_fill_color)
    float4 fill_color : A6;
#endif
#if !defined(HAS_UNIFORM_u_halo_color)
    float4 halo_color : A7;
#endif
#if !defined(HAS_UNIFORM_u_halo_width)
    float2 halo_width : A8;
#endif
#if !defined(HAS_UNIFORM_u_halo_blur)
    float2 halo_blur : A9;
#endif
};

struct FragmentStage {
    float4 position : SV_Position;
    float2 tex : TEXCOORD0;
    float3 data : TEXCOORD1; // gamma_scale, size, fade_opacity
#if !defined(HAS_UNIFORM_u_opacity)
    float opacity : TEXCOORD2;
#endif
#if !defined(HAS_UNIFORM_u_fill_color)
    float4 fill_color : COLOR0;
#endif
#if !defined(HAS_UNIFORM_u_halo_color)
    float4 halo_color : COLOR1;
#endif
#if !defined(HAS_UNIFORM_u_halo_width)
    float halo_width : TEXCOORD3;
#endif
#if !defined(HAS_UNIFORM_u_halo_blur)
    float halo_blur : TEXCOORD4;
#endif
};

Texture2D image : register(t0);
SamplerState image_sampler : register(s0);

FragmentStage vertexMain(VertexStage input) {
    const float2 a_pos = float2(input.pos_offset.xy) + drawable.translation;
    const float2 a_offset = float2(input.pos_offset.zw);
    const float2 a_tex = float2(input.data.xy);
    const float2 a_size = float2(input.data.zw);
    const float2 a_pxoffset = float2(input.pixeloffset.xy);

    const float4 projectedPoint = projectTileWithElevation(a_pos, 0.0);
    const float size = symbol_size(a_size, projectedPoint.w);
    const float fontScale = drawable.is_text_prop ? size / 24.0 : size;
    const float angle = -input.projected_pos[2] + symbol_rotation(a_pos, projectedPoint);

    FragmentStage output;
    output.position = symbol_position(input.projected_pos, angle, a_offset / 32.0 * fontScale + a_pxoffset, projectedPoint);
    output.tex = a_tex / drawable.texsize;
    output.data = float3(output.position.w, size, symbol_fade_opacity(input.fade_opacity));
#if !defined(HAS_UNIFORM_u_opacity)
    output.opacity = unpack_mix_float(input.opacity, drawable.opacity_t);
#endif
#if !defined(HAS_UNIFORM_u_fill_color)
    output.fill_color = unpack_mix_color(input.fill_color, drawable.fill_color_t);
#endif
#if !defined(HAS_UNIFORM_u_halo_color)
    output.halo_color = unpack_mix_color(input.halo_color, drawable.halo_color_t);
#endif
#if !defined(HAS_UNIFORM_u_halo_width)
    output.halo_width = unpack_mix_float(input.halo_width, drawable.halo_width_t);
#endif
#if !defined(HAS_UNIFORM_u_halo_blur)
    output.halo_blur = unpack_mix_float(input.halo_blur, drawable.halo_blur_t);
#endif
    return output;
}

float4 fragmentMain(FragmentStage input) : SV_Target {
#if defined(OVERDRAW_INSPECTOR)
    return float4(1, 1, 1, 1);
#endif

#if defined(HAS_UNIFORM_u_fill_color)
    const float4 fill_color = tileProps.is_text ? props.text_fill_color : props.icon_fill_color;
#else
    const float4 fill_color = input.fill_color;
#endif
#if defined(HAS_UNIFORM_u_halo_color)
    const float4 halo_color = tileProps.is_text ? props.text_halo_color : props.icon_halo_color;
#else
    const float4 halo_color = input.halo_color;
#endif
#if defined(HAS_UNIFORM_u_opacity)
    const float opacity = tileProps.is_text ? props.text_opacity : props.icon_opacity;
#else
    const float opacity = input.opacity;
#endif
#if defined(HAS_UNIFORM_u_halo_width)
    const float halo_width = tileProps.is_text ? props.text_halo_width : props.icon_halo_width;
#else
    const float halo_width = input.halo_width;
#endif
#if defined(HAS_UNIFORM_u_halo_blur)
    const float halo_blur = tileProps.is_text ? props.text_halo_blur : props.icon_halo_blur;
#else
    const float halo_blur = input.halo_blur;
#endif

    const float gamma_scale = input.data.x;
    const float size = input.data.y;
    const float fade_opacity = input.data.z;
    const float fontScale = tileProps.is_text ? size / 24.0 : size;

    const float dist = image.Sample(image_sampler, input.tex).a;
    const float alpha = symbol_sdf_alpha(dist, fontScale, gamma_scale, halo_width, halo_blur);
    const float4 color = tileProps.is_halo ? halo_color : fill_color;
    return color * (alpha * opacity * fade_opacity);
}
)";
};

template <>
struct ShaderSource<BuiltIn::SymbolTextAndIconShader, gfx::Backend::Type::D3D11> {
    static constexpr auto name = "SymbolTextAndIconShader";

    static constexpr std::array<AttributeInfo, 9> attributes{
        AttributeInfo{0, gfx::AttributeDataType::Short4, idSymbolPosOffsetAttribute},
        AttributeInfo{1, gfx::AttributeDataType::UShort4, idSymbolDataAttribute},
        AttributeInfo{3, gfx::AttributeDataType::Float3, idSymbolProjectedPosAttribute},
        AttributeInfo{4, gfx::AttributeDataType::Float, idSymbolFadeOpacityAttribute},
        AttributeInfo{5, gfx::AttributeDataType::Float2, idSymbolOpacityAttribute},
        AttributeInfo{6, gfx::AttributeDataType::Float4, idSymbolColorAttribute},
        AttributeInfo{7, gfx::AttributeDataType::Float4, idSymbolHaloColorAttribute},
        AttributeInfo{8, gfx::AttributeDataType::Float2, idSymbolHaloWidthAttribute},
        AttributeInfo{9, gfx::AttributeDataType::Float2, idSymbolHaloBlurAttribute},
    };
    static constexpr std::array<TextureInfo, 2> textures{
        TextureInfo{0, idSymbolImageTexture},
        TextureInfo{1, idSymbolImageIconTexture},
    };

    static constexpr auto prelude = symbolShaderPrelude;
    static constexpr auto source = R"(
struct VertexStage {
    int4 pos_offset : A0;
    uint4 data : A1;
    float3 projected_pos : A3;
    float fade_opacity : A4;
#if !defined(HAS_UNIFORM_u_opacity)
    float2 opacity : A5;
#endif
#if !defined(HAS_UNIFORM_u_fill_color)
    float4 fill_color : A6;
#endif
#if !defined(HAS_UNIFORM_u_halo_color)
    float4 halo_color : A7;
#endif
#if !defined(HAS_UNIFORM_u_halo_width)
    float2 halo_width : A8;
#endif
#if !defined(HAS_UNIFORM_u_halo_blur)
    float2 halo_blur : A9;
#endif
};

struct FragmentStage {
    float4 position : SV_Position;
    float2 tex : TEXCOORD0;
    float2 tex_icon : TEXCOORD1;
    float3 data : TEXCOORD2; // gamma_scale, size, fade_opacity
    nointerpolation float is_sdf : TEXCOORD3;
#if !defined(HAS_UNIFORM_u_opacity)
    float opacity : TEXCOORD4;
#endif
#if !defined(HAS_UNIFORM_u_fill_color)
    float4 fill_color : COLOR0;
#endif
#if !defined(HAS_UNIFORM_u_halo_color)
    float4 halo_color : COLOR1;
#endif
#if !defined(HAS_UNIFORM_u_halo_width)
    float halo_width : TEXCOORD5;
#endif
#if !defined(HAS_UNIFORM_u_halo_blur)
    float halo_blur : TEXCOORD6;
#endif
};

Texture2D glyph_image : register(t0);
SamplerState glyph_sampler : register(s0);
Texture2D icon_image : register(t1);
SamplerState icon_sampler : register(s1);

FragmentStage vertexMain(VertexStage input) {
    const float2 a_pos = float2(input.pos_offset.xy) + drawable.translation;
    const float2 a_offset = float2(input.pos_offset.zw);
    const float2 a_tex = float2(input.data.xy);
    const float2 a_size = float2(input.data.zw);
    const float a_size_min = floor(a_size[0] * 0.5);

    const float4 projectedPoint = projectTileWithElevation(a_pos, 0.0);
    const float size = symbol_size(a_size, projectedPoint.w);
    const float fontScale = size / 24.0;
    const float angle = -input.projected_pos[2] + symbol_rotation(a_pos, projectedPoint);

    FragmentStage output;
    output.position = symbol_position(input.projected_pos, angle, a_offset / 32.0 * fontScale, projectedPoint);
    output.tex = a_tex / drawable.texsize;
    output.tex_icon = a_tex / drawable.texsize_icon;
    output.data = float3(output.position.w, size, symbol_fade_opacity(input.fade_opacity));
    output.is_sdf = a_size[0] - 2.0 * a_size_min;
#if !defined(HAS_UNIFORM_u_opacity)
    output.opacity = unpack_mix_float(input.opacity, drawable.opacity_t);
#endif
#if !defined(HAS_UNIFORM_u_fill_color)
    output.fill_color = unpack_mix_color(input.fill_color, drawable.fill_color_t);
#endif
#if !defined(HAS_UNIFORM_u_halo_color)
    output.halo_color = unpack_mix_color(input.halo_color, drawable.halo_color_t);
#endif
#if !defined(HAS_UNIFORM_u_halo_width)
    output.halo_width = unpack_mix_float(input.halo_width, drawable.halo_width_t);
#endif
#if !defined(HAS_UNIFORM_u_halo_blur)
    output.halo_blur = unpack_mix_float(input.halo_blur, drawable.halo_blur_t);
#endif
    return output;
}

float4 fragmentMain(FragmentStage input) : SV_Target {
#if defined(OVERDRAW_INSPECTOR)
    return float4(1, 1, 1, 1);
#endif

#if defined(HAS_UNIFORM_u_fill_color)
    const float4 fill_color = tileProps.is_text ? props.text_fill_color : props.icon_fill_color;
#else
    const float4 fill_color = input.fill_color;
#endif
#if defined(HAS_UNIFORM_u_halo_color)
    const float4 halo_color = tileProps.is_text ? props.text_halo_color : props.icon_halo_color;
#else
    const float4 halo_color = input.halo_color;
#endif
#if defined(HAS_UNIFORM_u_opacity)
    const float opacity = tileProps.is_text ? props.text_opacity : props.icon_opacity;
#else
    const float opacity = input.opacity;
#endif
#if defined(HAS_UNIFORM_u_halo_width)
    const float halo_width = tileProps.is_text ? props.text_halo_width : props.icon_halo_width;
#else
    const float halo_width = input.halo_width;
#endif
#if defined(HAS_UNIFORM_u_halo_blur)
    const float halo_blur = tileProps.is_text ? props.text_halo_blur : props.icon_halo_blur;
#else
    const float halo_blur = input.halo_blur;
#endif

    const float fade_opacity = input.data.z;

    // Both atlases are sampled before branching: SM 4.0 needs the derivatives from outside the varying branch.
    const float4 icon = icon_image.Sample(icon_sampler, input.tex_icon);
    const float dist = glyph_image.Sample(glyph_sampler, input.tex).a;

    if (input.is_sdf == 0.0) {
        return icon * (opacity * fade_opacity);
    }

    const float gamma_scale = input.data.x;
    const float fontScale = input.data.y / 24.0;
    const float alpha = symbol_sdf_alpha(dist, fontScale, gamma_scale, halo_width, halo_blur);
    const float4 color = tileProps.is_halo ? halo_color : fill_color;
    return color * (alpha * opacity * fade_opacity);
}
)";
};

} // namespace shaders
} // namespace mln
