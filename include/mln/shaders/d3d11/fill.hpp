#pragma once

#include <mln/shaders/d3d11/shader_program.hpp>
#include <mln/shaders/fill_layer_ubo.hpp>
#include <mln/shaders/shader_defines.hpp>
#include <mln/shaders/shader_source.hpp>

namespace mln {
namespace shaders {

constexpr auto fillShaderPrelude = R"(
struct FillEvaluatedPropsUBO {
    float4 color;
    float4 outline_color;
    float opacity;
    float fade;
    float from_scale;
    float to_scale;
};
cbuffer FillEvaluatedProps : CBUFFER(idFillEvaluatedPropsUBO) { FillEvaluatedPropsUBO props; };
)";

template <>
struct ShaderSource<BuiltIn::FillShader, gfx::Backend::Type::D3D11> {
    static constexpr auto name = "FillShader";

    static constexpr std::array<AttributeInfo, 3> attributes{
        AttributeInfo{0, gfx::AttributeDataType::Short2, idFillPosVertexAttribute},
        AttributeInfo{1, gfx::AttributeDataType::Float4, idFillColorVertexAttribute},
        AttributeInfo{2, gfx::AttributeDataType::Float2, idFillOpacityVertexAttribute},
    };
    static constexpr std::array<TextureInfo, 0> textures{};

    static constexpr auto prelude = fillShaderPrelude;
    static constexpr auto source = R"(
struct FillDrawableUBO {
    float4x4 mat;
    float color_t;
    float opacity_t;
    float pad1;
    float pad2;
};
cbuffer FillDrawable : CBUFFER(idFillDrawableUBO) { FillDrawableUBO drawable; };

struct VertexStage {
    int2 position : A0;
#if !defined(HAS_UNIFORM_u_color)
    float4 color : A1;
#endif
#if !defined(HAS_UNIFORM_u_opacity)
    float2 opacity : A2;
#endif
};

struct FragmentStage {
    float4 position : SV_Position;
#if !defined(HAS_UNIFORM_u_color)
    float4 color : COLOR0;
#endif
#if !defined(HAS_UNIFORM_u_opacity)
    float opacity : TEXCOORD0;
#endif
};

FragmentStage vertexMain(VertexStage input) {
    FragmentStage output;
    output.position = mul(drawable.mat, float4(float2(input.position), 0.0, 1.0));
#if !defined(HAS_UNIFORM_u_color)
    output.color = unpack_mix_color(input.color, drawable.color_t);
#endif
#if !defined(HAS_UNIFORM_u_opacity)
    output.opacity = unpack_mix_float(input.opacity, drawable.opacity_t);
#endif
    return output;
}

float4 fragmentMain(FragmentStage input) : SV_Target {
#if defined(OVERDRAW_INSPECTOR)
    return float4(1, 1, 1, 1);
#endif

#if defined(HAS_UNIFORM_u_color)
    const float4 color = props.color;
#else
    const float4 color = input.color;
#endif

#if defined(HAS_UNIFORM_u_opacity)
    const float opacity = props.opacity;
#else
    const float opacity = input.opacity;
#endif

    return color * opacity;
}
)";
};

/// Drawn as line lists, which D3D11 rasterizes 1 px wide whatever width the layer asks for.
template <>
struct ShaderSource<BuiltIn::FillOutlineShader, gfx::Backend::Type::D3D11> {
    static constexpr auto name = "FillOutlineShader";

    static constexpr std::array<AttributeInfo, 3> attributes{
        AttributeInfo{0, gfx::AttributeDataType::Short2, idFillPosVertexAttribute},
        AttributeInfo{1, gfx::AttributeDataType::Float4, idFillOutlineColorVertexAttribute},
        AttributeInfo{2, gfx::AttributeDataType::Float2, idFillOpacityVertexAttribute},
    };
    static constexpr std::array<TextureInfo, 0> textures{};

    static constexpr auto prelude = fillShaderPrelude;
    static constexpr auto source = R"(
struct FillOutlineDrawableUBO {
    float4x4 mat;
    float outline_color_t;
    float opacity_t;
    float pad1;
    float pad2;
};
cbuffer FillOutlineDrawable : CBUFFER(idFillDrawableUBO) { FillOutlineDrawableUBO drawable; };

struct VertexStage {
    int2 position : A0;
#if !defined(HAS_UNIFORM_u_outline_color)
    float4 outline_color : A1;
#endif
#if !defined(HAS_UNIFORM_u_opacity)
    float2 opacity : A2;
#endif
};

struct FragmentStage {
    float4 position : SV_Position;
#if !defined(HAS_UNIFORM_u_outline_color)
    float4 outline_color : COLOR0;
#endif
#if !defined(HAS_UNIFORM_u_opacity)
    float opacity : TEXCOORD0;
#endif
};

FragmentStage vertexMain(VertexStage input) {
    FragmentStage output;
    output.position = mul(drawable.mat, float4(float2(input.position), 0.0, 1.0));
#if !defined(HAS_UNIFORM_u_outline_color)
    output.outline_color = unpack_mix_color(input.outline_color, drawable.outline_color_t);
#endif
#if !defined(HAS_UNIFORM_u_opacity)
    output.opacity = unpack_mix_float(input.opacity, drawable.opacity_t);
#endif
    return output;
}

float4 fragmentMain(FragmentStage input) : SV_Target {
#if defined(OVERDRAW_INSPECTOR)
    return float4(1, 1, 1, 1);
#endif

#if defined(HAS_UNIFORM_u_outline_color)
    const float4 color = props.outline_color;
#else
    const float4 color = input.outline_color;
#endif

#if defined(HAS_UNIFORM_u_opacity)
    const float opacity = props.opacity;
#else
    const float opacity = input.opacity;
#endif

    return color * opacity;
}
)";
};

// Both pattern shaders share the vertex stage; the outline variant only adds the distance fade.
constexpr auto fillPatternShaderPrelude = R"(
struct FillEvaluatedPropsUBO {
    float4 color;
    float4 outline_color;
    float opacity;
    float fade;
    float from_scale;
    float to_scale;
};
cbuffer FillEvaluatedProps : CBUFFER(idFillEvaluatedPropsUBO) { FillEvaluatedPropsUBO props; };

struct FillPatternDrawableUBO {
    float4x4 mat;
    float2 pixel_coord_upper;
    float2 pixel_coord_lower;
    float tile_ratio;
    float pattern_from_t;
    float pattern_to_t;
    float opacity_t;
    float color_t;
    float pad1;
    float pad2;
    float pad3;
};
cbuffer FillPatternDrawable : CBUFFER(idFillDrawableUBO) { FillPatternDrawableUBO drawable; };

struct FillPatternTilePropsUBO {
    float4 pattern_from;
    float4 pattern_to;
    float2 texsize;
    float sdf;
    float pad2;
};
cbuffer FillPatternTileProps : CBUFFER(idFillTilePropsUBO) { FillPatternTilePropsUBO tileProps; };

struct VertexStage {
    int2 position : A0;
#if !defined(HAS_UNIFORM_u_color)
    float4 color : A1;
#endif
#if !defined(HAS_UNIFORM_u_pattern_from)
    uint4 pattern_from : A2;
#endif
#if !defined(HAS_UNIFORM_u_pattern_to)
    uint4 pattern_to : A3;
#endif
#if !defined(HAS_UNIFORM_u_opacity)
    float2 opacity : A4;
#endif
};

struct FragmentStage {
    float4 position : SV_Position;
    float2 pos_a : TEXCOORD0;
    float2 pos_b : TEXCOORD1;
    float2 pos : TEXCOORD2;
#if !defined(HAS_UNIFORM_u_color)
    float4 color : COLOR0;
#endif
#if !defined(HAS_UNIFORM_u_pattern_from)
    nointerpolation float4 pattern_from : TEXCOORD3;
#endif
#if !defined(HAS_UNIFORM_u_pattern_to)
    nointerpolation float4 pattern_to : TEXCOORD4;
#endif
#if !defined(HAS_UNIFORM_u_opacity)
    float opacity : TEXCOORD5;
#endif
};

Texture2D image : register(t0);
SamplerState image_sampler : register(s0);

FragmentStage fill_pattern_vertex(VertexStage input) {
#if defined(HAS_UNIFORM_u_pattern_from)
    const float4 pattern_from = tileProps.pattern_from;
#else
    const float4 pattern_from = float4(input.pattern_from);
#endif
#if defined(HAS_UNIFORM_u_pattern_to)
    const float4 pattern_to = tileProps.pattern_to;
#else
    const float4 pattern_to = float4(input.pattern_to);
#endif

    const float2 display_size_a = (pattern_from.zw - pattern_from.xy) / paintParams.pixel_ratio;
    const float2 display_size_b = (pattern_to.zw - pattern_to.xy) / paintParams.pixel_ratio;
    const float2 pos = float2(input.position);

    FragmentStage output;
    output.position = mul(drawable.mat, float4(pos, 0, 1));
    output.pos_a = get_pattern_pos(drawable.pixel_coord_upper, drawable.pixel_coord_lower,
                                   props.from_scale * display_size_a, drawable.tile_ratio, pos);
    output.pos_b = get_pattern_pos(drawable.pixel_coord_upper, drawable.pixel_coord_lower,
                                   props.to_scale * display_size_b, drawable.tile_ratio, pos);
    // In pixels from the top left, to compare with SV_Position.
    output.pos = (output.position.xy / output.position.w * float2(1.0, -1.0) + 1.0) / 2.0 * paintParams.world_size;
#if !defined(HAS_UNIFORM_u_color)
    output.color = unpack_mix_color(input.color, drawable.color_t);
#endif
#if !defined(HAS_UNIFORM_u_pattern_from)
    output.pattern_from = pattern_from;
#endif
#if !defined(HAS_UNIFORM_u_pattern_to)
    output.pattern_to = pattern_to;
#endif
#if !defined(HAS_UNIFORM_u_opacity)
    output.opacity = unpack_mix_float(input.opacity, drawable.opacity_t);
#endif
    return output;
}

float4 fill_pattern_color(FragmentStage input, const float alpha) {
#if defined(HAS_UNIFORM_u_color)
    const float4 color = props.color;
#else
    const float4 color = input.color;
#endif
#if defined(HAS_UNIFORM_u_pattern_from)
    const float4 pattern_from = tileProps.pattern_from;
#else
    const float4 pattern_from = input.pattern_from;
#endif
#if defined(HAS_UNIFORM_u_pattern_to)
    const float4 pattern_to = tileProps.pattern_to;
#else
    const float4 pattern_to = input.pattern_to;
#endif
#if defined(HAS_UNIFORM_u_opacity)
    const float opacity = props.opacity;
#else
    const float opacity = input.opacity;
#endif

    const float2 texsize = tileProps.texsize;
    if (texsize.x < 1.0 || texsize.y < 1.0) {
        discard;
    }

    const float2 pos_a = lerp(pattern_from.xy / texsize, pattern_from.zw / texsize, glMod(input.pos_a, 1.0));
    const float4 color1 = image.Sample(image_sampler, pos_a);
    const float2 pos_b = lerp(pattern_to.xy / texsize, pattern_to.zw / texsize, glMod(input.pos_b, 1.0));
    const float4 color2 = image.Sample(image_sampler, pos_b);

    // Derivatives are taken outside the branch, which SM 4.0 cannot prove uniform.
    const float sdf_gamma_a = max(fwidth(color1.a) * 0.5, 1.0 / 255.0 / 16.0);
    const float sdf_gamma_b = max(fwidth(color2.a) * 0.5, 1.0 / 255.0 / 16.0);

    if (tileProps.sdf > 0.5) {
        const float sdf_edge = (256.0 - 64.0) / 256.0;
        const float sdf_alpha_a = smoothstep(sdf_edge - sdf_gamma_a, sdf_edge + sdf_gamma_a, color1.a);
        const float sdf_alpha_b = smoothstep(sdf_edge - sdf_gamma_b, sdf_edge + sdf_gamma_b, color2.a);
        return lerp(color * sdf_alpha_a, color * sdf_alpha_b, props.fade) * (alpha * opacity);
    }
    return lerp(color1, color2, props.fade) * (alpha * opacity);
}
)";

template <>
struct ShaderSource<BuiltIn::FillPatternShader, gfx::Backend::Type::D3D11> {
    static constexpr auto name = "FillPatternShader";

    static constexpr std::array<AttributeInfo, 5> attributes{
        AttributeInfo{0, gfx::AttributeDataType::Short2, idFillPosVertexAttribute},
        AttributeInfo{1, gfx::AttributeDataType::Float4, idFillColorVertexAttribute},
        AttributeInfo{2, gfx::AttributeDataType::UShort4, idFillPatternFromVertexAttribute},
        AttributeInfo{3, gfx::AttributeDataType::UShort4, idFillPatternToVertexAttribute},
        AttributeInfo{4, gfx::AttributeDataType::Float2, idFillOpacityVertexAttribute},
    };
    static constexpr std::array<TextureInfo, 1> textures{
        TextureInfo{0, idFillImageTexture},
    };

    static constexpr auto prelude = fillPatternShaderPrelude;
    static constexpr auto source = R"(
FragmentStage vertexMain(VertexStage input) {
    return fill_pattern_vertex(input);
}

float4 fragmentMain(FragmentStage input) : SV_Target {
#if defined(OVERDRAW_INSPECTOR)
    return float4(1, 1, 1, 1);
#endif
    return fill_pattern_color(input, 1.0);
}
)";
};

/// Drawn as line lists like the plain outline; the fade by distance stands in for antialiasing.
template <>
struct ShaderSource<BuiltIn::FillOutlinePatternShader, gfx::Backend::Type::D3D11> {
    static constexpr auto name = "FillOutlinePatternShader";

    static constexpr std::array<AttributeInfo, 5> attributes{
        AttributeInfo{0, gfx::AttributeDataType::Short2, idFillPosVertexAttribute},
        AttributeInfo{1, gfx::AttributeDataType::Float4, idFillColorVertexAttribute},
        AttributeInfo{2, gfx::AttributeDataType::UShort4, idFillPatternFromVertexAttribute},
        AttributeInfo{3, gfx::AttributeDataType::UShort4, idFillPatternToVertexAttribute},
        AttributeInfo{4, gfx::AttributeDataType::Float2, idFillOpacityVertexAttribute},
    };
    static constexpr std::array<TextureInfo, 1> textures{
        TextureInfo{0, idFillImageTexture},
    };

    static constexpr auto prelude = fillPatternShaderPrelude;
    static constexpr auto source = R"(
FragmentStage vertexMain(VertexStage input) {
    return fill_pattern_vertex(input);
}

float4 fragmentMain(FragmentStage input) : SV_Target {
#if defined(OVERDRAW_INSPECTOR)
    return float4(1, 1, 1, 1);
#endif
    const float dist = length(input.pos - input.position.xy);
    return fill_pattern_color(input, 1.0 - smoothstep(0.0, 1.0, dist));
}
)";
};

} // namespace shaders
} // namespace mln
