#pragma once

#include <mln/shaders/d3d11/shader_program.hpp>
#include <mln/shaders/line_layer_ubo.hpp>
#include <mln/shaders/shader_defines.hpp>
#include <mln/shaders/shader_source.hpp>

namespace mln {
namespace shaders {

constexpr auto lineShaderPrelude = R"(
struct LineEvaluatedPropsUBO {
    float4 color;
    float blur;
    float opacity;
    float gapwidth;
    float offset;
    float width;
    float floorwidth;
    uint expressionMask;
    float pad1;
};
cbuffer LineEvaluatedProps : CBUFFER(idLineEvaluatedPropsUBO) { LineEvaluatedPropsUBO props; };

struct LineVertex {
    float4 position;
    float2 width2;
    float2 normal;
    float gamma_scale;
    float tile_x;
};

LineVertex line_vertex(const int2 pos_normal, const uint4 data, const float4x4 mat, const float ratio,
                       const float gapwidth_, const float offset_, const float width) {
    const float gapwidth = gapwidth_ / 2;
    const float offset = offset_ * -1;

    // the distance over which the line edge fades out.
    // Retina devices need a smaller distance to avoid aliasing.
    const float ANTIALIASING = 1.0 / paintParams.pixel_ratio / 2.0;

    const float2 a_extrude = float2(data.xy) - 128.0;
    const float a_direction = glMod(float(data.z), 4.0) - 1.0;
    const float2 pos = floor(float2(pos_normal) * 0.5);

    // x is 1 if it's a round cap, 0 otherwise
    // y is 1 if the normal points up, and -1 if it points down
    // We store these in the least significant bit of a_pos_normal
    const float2 normal = float2(pos_normal) - 2.0 * pos;
    const float2 v_normal = float2(normal.x, normal.y * 2.0 - 1.0);

    const float halfwidth = width / 2.0;
    const float inset = gapwidth + (gapwidth > 0.0 ? ANTIALIASING : 0.0);
    const float outset = gapwidth + halfwidth * (gapwidth > 0.0 ? 2.0 : 1.0) + (halfwidth == 0.0 ? 0.0 : ANTIALIASING);

    // Scale the extrusion vector down to a normal and then up by the line width of this vertex.
    const float2 dist = outset * a_extrude * LINE_NORMAL_SCALE;

    // Calculate the offset when drawing a line that is to the side of the actual line.
    // We do this by creating a vector that points towards the extrude, but rotate
    // it when we're drawing round end points (a_direction = -1 or 1) since their
    // extrude vector points in another direction.
    // This is the GL `v * mat2(t, -u, u, t)`, written out because HLSL fills matrices by rows.
    const float u = 0.5 * a_direction;
    const float t = 1.0 - abs(u);
    const float2 v = offset * a_extrude * LINE_NORMAL_SCALE * v_normal.y;
    const float2 offset2 = float2(v.x * t - v.y * u, v.x * u + v.y * t);

    LineVertex result;
#if defined(PROJECTION_GLOBE)
    const float thickness = projectLineThickness(pos.y);
    const float2 extruded = pos + (offset2 + dist) / ratio * thickness;
    const float4 position = projectTile(extruded);
    const float4 projected_extrude = position - projectTile(pos + offset2 / ratio * thickness);
    result.tile_x = antimeridianClipX(extruded);
#else
    const float4 projected_extrude = mul(mat, float4(dist / ratio, 0.0, 0.0));
    const float4 position = mul(mat, float4(pos + offset2 / ratio, 0.0, 1.0)) + projected_extrude;
    result.tile_x = 0.0;
#endif

    // calculate how much the perspective view squishes or stretches the extrude
    const float extrude_length_without_perspective = length(dist);
    const float extrude_length_with_perspective = length(projected_extrude.xy / position.w * paintParams.units_to_pixels);

    result.position = position;
    result.width2 = float2(outset, inset);
    result.normal = v_normal;
    result.gamma_scale = extrude_length_without_perspective / extrude_length_with_perspective;
    return result;
}

float line_alpha(const float2 normal, const float2 width2, const float gamma_scale, const float blur) {
    // Calculate the distance of the pixel from the line in pixels.
    const float dist = length(normal) * width2.x;

    // Calculate the antialiasing fade factor. This is either when fading in the
    // line in case of an offset line (width2.y) or when fading out (width2.x)
    const float blur2 = (blur + 1.0 / paintParams.pixel_ratio) * gamma_scale;
    return clamp(min(dist - (width2.y - blur2), width2.x - dist) / blur2, 0.0, 1.0);
}
)";

template <>
struct ShaderSource<BuiltIn::LineShader, gfx::Backend::Type::D3D11> {
    static constexpr auto name = "LineShader";

    static constexpr std::array<AttributeInfo, 8> attributes{
        AttributeInfo{0, gfx::AttributeDataType::Short2, idLinePosNormalVertexAttribute},
        AttributeInfo{1, gfx::AttributeDataType::UByte4, idLineDataVertexAttribute},
        AttributeInfo{2, gfx::AttributeDataType::Float4, idLineColorVertexAttribute},
        AttributeInfo{3, gfx::AttributeDataType::Float2, idLineBlurVertexAttribute},
        AttributeInfo{4, gfx::AttributeDataType::Float2, idLineOpacityVertexAttribute},
        AttributeInfo{5, gfx::AttributeDataType::Float2, idLineGapWidthVertexAttribute},
        AttributeInfo{6, gfx::AttributeDataType::Float2, idLineOffsetVertexAttribute},
        AttributeInfo{7, gfx::AttributeDataType::Float2, idLineWidthVertexAttribute},
    };
    static constexpr std::array<TextureInfo, 0> textures{};

    static constexpr auto prelude = lineShaderPrelude;
    static constexpr auto source = R"(
struct LineDrawableUBO {
    float4x4 mat;
    float ratio;
    float color_t;
    float blur_t;
    float opacity_t;
    float gapwidth_t;
    float offset_t;
    float width_t;
    float pad1;
};
cbuffer LineDrawable : CBUFFER(idLineDrawableUBO) { LineDrawableUBO drawable; };

struct VertexStage {
    int2 pos_normal : A0;
    uint4 data : A1;
#if !defined(HAS_UNIFORM_u_color)
    float4 color : A2;
#endif
#if !defined(HAS_UNIFORM_u_blur)
    float2 blur : A3;
#endif
#if !defined(HAS_UNIFORM_u_opacity)
    float2 opacity : A4;
#endif
#if !defined(HAS_UNIFORM_u_gapwidth)
    float2 gapwidth : A5;
#endif
#if !defined(HAS_UNIFORM_u_offset)
    float2 offset : A6;
#endif
#if !defined(HAS_UNIFORM_u_width)
    float2 width : A7;
#endif
};

struct FragmentStage {
    float4 position : SV_Position;
    float2 width2 : TEXCOORD0;
    float2 normal : TEXCOORD1;
    float gamma_scale : TEXCOORD2;
#if defined(PROJECTION_GLOBE)
    float tile_x : TEXCOORD8;
#endif
#if !defined(HAS_UNIFORM_u_color)
    float4 color : COLOR0;
#endif
#if !defined(HAS_UNIFORM_u_blur)
    float blur : TEXCOORD3;
#endif
#if !defined(HAS_UNIFORM_u_opacity)
    float opacity : TEXCOORD4;
#endif
};

FragmentStage vertexMain(VertexStage input) {
#if defined(HAS_UNIFORM_u_gapwidth)
    const float gapwidth = props.gapwidth;
#else
    const float gapwidth = unpack_mix_float(input.gapwidth, drawable.gapwidth_t);
#endif
#if defined(HAS_UNIFORM_u_offset)
    const float offset = props.offset;
#else
    const float offset = unpack_mix_float(input.offset, drawable.offset_t);
#endif
#if defined(HAS_UNIFORM_u_width)
    const float width = props.width;
#else
    const float width = unpack_mix_float(input.width, drawable.width_t);
#endif

    const LineVertex lv = line_vertex(input.pos_normal, input.data, drawable.mat, drawable.ratio, gapwidth, offset, width);

    FragmentStage output;
    output.position = lv.position;
    output.width2 = lv.width2;
    output.normal = lv.normal;
    output.gamma_scale = lv.gamma_scale;
#if defined(PROJECTION_GLOBE)
    output.tile_x = lv.tile_x;
#endif
#if !defined(HAS_UNIFORM_u_color)
    output.color = unpack_mix_color(input.color, drawable.color_t);
#endif
#if !defined(HAS_UNIFORM_u_blur)
    output.blur = unpack_mix_float(input.blur, drawable.blur_t);
#endif
#if !defined(HAS_UNIFORM_u_opacity)
    output.opacity = unpack_mix_float(input.opacity, drawable.opacity_t);
#endif
    return output;
}

float4 fragmentMain(FragmentStage input) : SV_Target {
#if defined(PROJECTION_GLOBE)
    if (input.tile_x < 0.0 || input.tile_x >= 8192.0) {
        discard;
    }
#endif
#if defined(OVERDRAW_INSPECTOR)
    return float4(1, 1, 1, 1);
#endif

#if defined(HAS_UNIFORM_u_color)
    const float4 color = props.color;
#else
    const float4 color = input.color;
#endif
#if defined(HAS_UNIFORM_u_blur)
    const float blur = props.blur;
#else
    const float blur = input.blur;
#endif
#if defined(HAS_UNIFORM_u_opacity)
    const float opacity = props.opacity;
#else
    const float opacity = input.opacity;
#endif

    return color * (line_alpha(input.normal, input.width2, input.gamma_scale, blur) * opacity);
}
)";
};

template <>
struct ShaderSource<BuiltIn::LineSDFShader, gfx::Backend::Type::D3D11> {
    static constexpr auto name = "LineSDFShader";

    static constexpr std::array<AttributeInfo, 9> attributes{
        AttributeInfo{0, gfx::AttributeDataType::Short2, idLinePosNormalVertexAttribute},
        AttributeInfo{1, gfx::AttributeDataType::UByte4, idLineDataVertexAttribute},
        AttributeInfo{2, gfx::AttributeDataType::Float4, idLineColorVertexAttribute},
        AttributeInfo{3, gfx::AttributeDataType::Float2, idLineBlurVertexAttribute},
        AttributeInfo{4, gfx::AttributeDataType::Float2, idLineOpacityVertexAttribute},
        AttributeInfo{5, gfx::AttributeDataType::Float2, idLineGapWidthVertexAttribute},
        AttributeInfo{6, gfx::AttributeDataType::Float2, idLineOffsetVertexAttribute},
        AttributeInfo{7, gfx::AttributeDataType::Float2, idLineWidthVertexAttribute},
        AttributeInfo{8, gfx::AttributeDataType::Float2, idLineFloorWidthVertexAttribute},
    };
    static constexpr std::array<TextureInfo, 1> textures{
        TextureInfo{0, idLineImageTexture},
    };

    static constexpr auto prelude = lineShaderPrelude;
    static constexpr auto source = R"(
// Distances are scaled before they go into the buffers so long segments fit; this undoes it.
#define LINE_DISTANCE_SCALE 2.0

struct LineSDFDrawableUBO {
    float4x4 mat;
    float2 patternscale_a;
    float2 patternscale_b;
    float tex_y_a;
    float tex_y_b;
    float ratio;
    float color_t;
    float blur_t;
    float opacity_t;
    float gapwidth_t;
    float offset_t;
    float width_t;
    float floorwidth_t;
    float pad1;
    float pad2;
};
cbuffer LineSDFDrawable : CBUFFER(idLineDrawableUBO) { LineSDFDrawableUBO drawable; };

struct LineSDFTilePropsUBO {
    float sdfgamma;
    float sdf_mix;
    float pad1;
    float pad2;
};
cbuffer LineSDFTileProps : CBUFFER(idLineTilePropsUBO) { LineSDFTilePropsUBO tileProps; };

struct VertexStage {
    int2 pos_normal : A0;
    uint4 data : A1;
#if !defined(HAS_UNIFORM_u_color)
    float4 color : A2;
#endif
#if !defined(HAS_UNIFORM_u_blur)
    float2 blur : A3;
#endif
#if !defined(HAS_UNIFORM_u_opacity)
    float2 opacity : A4;
#endif
#if !defined(HAS_UNIFORM_u_gapwidth)
    float2 gapwidth : A5;
#endif
#if !defined(HAS_UNIFORM_u_offset)
    float2 offset : A6;
#endif
#if !defined(HAS_UNIFORM_u_width)
    float2 width : A7;
#endif
#if !defined(HAS_UNIFORM_u_floorwidth)
    float2 floorwidth : A8;
#endif
};

struct FragmentStage {
    float4 position : SV_Position;
    float2 width2 : TEXCOORD0;
    float2 normal : TEXCOORD1;
    float gamma_scale : TEXCOORD2;
#if defined(PROJECTION_GLOBE)
    float tile_x : TEXCOORD8;
#endif
    float2 tex_a : TEXCOORD3;
    float2 tex_b : TEXCOORD4;
#if !defined(HAS_UNIFORM_u_color)
    float4 color : COLOR0;
#endif
#if !defined(HAS_UNIFORM_u_blur)
    float blur : TEXCOORD5;
#endif
#if !defined(HAS_UNIFORM_u_opacity)
    float opacity : TEXCOORD6;
#endif
#if !defined(HAS_UNIFORM_u_floorwidth)
    float floorwidth : TEXCOORD7;
#endif
};

Texture2D image : register(t0);
SamplerState image_sampler : register(s0);

FragmentStage vertexMain(VertexStage input) {
#if defined(HAS_UNIFORM_u_gapwidth)
    const float gapwidth = props.gapwidth;
#else
    const float gapwidth = unpack_mix_float(input.gapwidth, drawable.gapwidth_t);
#endif
#if defined(HAS_UNIFORM_u_offset)
    const float offset = props.offset;
#else
    const float offset = unpack_mix_float(input.offset, drawable.offset_t);
#endif
#if defined(HAS_UNIFORM_u_width)
    const float width = props.width;
#else
    const float width = unpack_mix_float(input.width, drawable.width_t);
#endif
#if defined(HAS_UNIFORM_u_floorwidth)
    const float floorwidth = props.floorwidth;
#else
    const float floorwidth = unpack_mix_float(input.floorwidth, drawable.floorwidth_t);
#endif

    const LineVertex lv = line_vertex(input.pos_normal, input.data, drawable.mat, drawable.ratio, gapwidth, offset, width);
    const float a_linesofar = (floor(float(input.data.z) / 4.0) + float(input.data.w) * 64.0) * LINE_DISTANCE_SCALE;

    FragmentStage output;
    output.position = lv.position;
    output.width2 = lv.width2;
    output.normal = lv.normal;
    output.gamma_scale = lv.gamma_scale;
#if defined(PROJECTION_GLOBE)
    output.tile_x = lv.tile_x;
#endif
    output.tex_a = float2(a_linesofar * drawable.patternscale_a.x / floorwidth, lv.normal.y * drawable.patternscale_a.y + drawable.tex_y_a);
    output.tex_b = float2(a_linesofar * drawable.patternscale_b.x / floorwidth, lv.normal.y * drawable.patternscale_b.y + drawable.tex_y_b);
#if !defined(HAS_UNIFORM_u_color)
    output.color = unpack_mix_color(input.color, drawable.color_t);
#endif
#if !defined(HAS_UNIFORM_u_blur)
    output.blur = unpack_mix_float(input.blur, drawable.blur_t);
#endif
#if !defined(HAS_UNIFORM_u_opacity)
    output.opacity = unpack_mix_float(input.opacity, drawable.opacity_t);
#endif
#if !defined(HAS_UNIFORM_u_floorwidth)
    output.floorwidth = floorwidth;
#endif
    return output;
}

float4 fragmentMain(FragmentStage input) : SV_Target {
#if defined(PROJECTION_GLOBE)
    if (input.tile_x < 0.0 || input.tile_x >= 8192.0) {
        discard;
    }
#endif
#if defined(OVERDRAW_INSPECTOR)
    return float4(1, 1, 1, 1);
#endif

#if defined(HAS_UNIFORM_u_color)
    const float4 color = props.color;
#else
    const float4 color = input.color;
#endif
#if defined(HAS_UNIFORM_u_blur)
    const float blur = props.blur;
#else
    const float blur = input.blur;
#endif
#if defined(HAS_UNIFORM_u_opacity)
    const float opacity = props.opacity;
#else
    const float opacity = input.opacity;
#endif
#if defined(HAS_UNIFORM_u_floorwidth)
    const float floorwidth = props.floorwidth;
#else
    const float floorwidth = input.floorwidth;
#endif

    const float sdfdist_a = image.Sample(image_sampler, input.tex_a).a;
    const float sdfdist_b = image.Sample(image_sampler, input.tex_b).a;
    const float sdfdist = lerp(sdfdist_a, sdfdist_b, tileProps.sdf_mix);
    const float dash = smoothstep(0.5 - tileProps.sdfgamma / floorwidth, 0.5 + tileProps.sdfgamma / floorwidth, sdfdist);

    return color * (line_alpha(input.normal, input.width2, input.gamma_scale, blur) * dash * opacity);
}
)";
};

} // namespace shaders
} // namespace mln
