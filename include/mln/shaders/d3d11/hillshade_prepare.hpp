#pragma once

#include <mln/shaders/d3d11/shader_program.hpp>
#include <mln/shaders/hillshade_prepare_layer_ubo.hpp>
#include <mln/shaders/shader_defines.hpp>
#include <mln/shaders/shader_source.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::HillshadePrepareShader, gfx::Backend::Type::D3D11> {
    static constexpr auto name = "HillshadePrepareShader";

    static constexpr std::array<AttributeInfo, 2> attributes{
        AttributeInfo{0, gfx::AttributeDataType::Short2, idHillshadePosVertexAttribute},
        AttributeInfo{1, gfx::AttributeDataType::Short2, idHillshadeTexturePosVertexAttribute},
    };
    static constexpr std::array<TextureInfo, 1> textures{
        TextureInfo{0, idHillshadeImageTexture},
    };

    static constexpr auto prelude = "";
    static constexpr auto source = R"(
struct HillshadePrepareDrawableUBO {
    float4x4 mat;
};
cbuffer HillshadePrepareDrawable : CBUFFER(idHillshadePrepareDrawableUBO) { HillshadePrepareDrawableUBO drawable; };

struct HillshadePrepareTilePropsUBO {
    float4 unpack;
    float2 dimension;
    float zoom;
    float maxzoom;
};
cbuffer HillshadePrepareTileProps : CBUFFER(idHillshadePrepareTilePropsUBO) { HillshadePrepareTilePropsUBO tileProps; };

Texture2D image : register(t0);
SamplerState image_sampler : register(s0);

struct VertexStage {
    int2 position : A0;
    int2 texture_pos : A1;
};

struct FragmentStage {
    float4 position : SV_Position;
    float2 pos : TEXCOORD0;
};

FragmentStage vertexMain(VertexStage input) {
    FragmentStage output;
    output.position = mul(drawable.mat, float4(float2(input.position), 0, 1));

    const float2 epsilon = 1.0 / tileProps.dimension;
    const float scale = (tileProps.dimension.x - 2.0) / tileProps.dimension.x;
    output.pos = (float2(input.texture_pos) / 8192.0) * scale + epsilon;
    return output;
}

float getElevation(float2 coord) {
    // Convert encoded elevation value to meters
    float4 data = image.Sample(image_sampler, coord) * 255.0;
    data.a = -1.0;
    return dot(data, tileProps.unpack);
}

float4 fragmentMain(FragmentStage input) : SV_Target {
#if defined(OVERDRAW_INSPECTOR)
    return float4(1, 1, 1, 1);
#endif

    float2 epsilon = 1.0 / tileProps.dimension;
    float tileSize = tileProps.dimension.x - 2.0;

    // queried pixels (using Sobel operator kernel):
    // +-----------+
    // |   |   |   |
    // | a | b | c |
    // |   |   |   |
    // +-----------+
    // |   |   |   |
    // | d | e | f |
    // |   |   |   |
    // +-----------+
    // |   |   |   |
    // | g | h | i |
    // |   |   |   |
    // +-----------+
    float a = getElevation(input.pos + float2(-epsilon.x, -epsilon.y));
    float b = getElevation(input.pos + float2(0, -epsilon.y));
    float c = getElevation(input.pos + float2(epsilon.x, -epsilon.y));
    float d = getElevation(input.pos + float2(-epsilon.x, 0));
    float f = getElevation(input.pos + float2(epsilon.x, 0));
    float g = getElevation(input.pos + float2(-epsilon.x, epsilon.y));
    float h = getElevation(input.pos + float2(0, epsilon.y));
    float i = getElevation(input.pos + float2(epsilon.x, epsilon.y));

    // Convert the raw pixel-space derivative (slope) into world-space slope.
    // The conversion factor is: tileSize / (8 * meters_per_pixel).
    // meters_per_pixel is calculated as pow(2.0, 28.2562 - u_zoom).
    // The exaggeration factor is applied to scale the effect at lower zooms.
    float exaggerationFactor = tileProps.zoom < 2.0 ? 0.4 : tileProps.zoom < 4.5 ? 0.35 : 0.3;
    float exaggeration = tileProps.zoom < 15.0 ? (tileProps.zoom - 15.0) * exaggerationFactor : 0.0;

    float2 deriv = float2(
        (c + f + f + i) - (a + d + d + g),
        (g + h + h + i) - (a + b + b + c)
    ) * tileSize / pow(2.0, exaggeration + (28.2562 - tileProps.zoom));

    // Encode the derivative into the color channels (r and g)
    // The derivative is scaled from world-space slope to the range [0, 1] for texture storage.
    // The maximum possible world-space derivative is assumed to be 4 (hence division by 8.0).
    float4 color = clamp(float4(
        deriv.x / 8.0 + 0.5,
        deriv.y / 8.0 + 0.5,
        1.0,
        1.0), 0.0, 1.0);

    return color;
}
)";
};

} // namespace shaders
} // namespace mln
