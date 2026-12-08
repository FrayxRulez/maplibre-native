#pragma once

#include <mln/shaders/background_layer_ubo.hpp>
#include <mln/shaders/d3d11/shader_program.hpp>
#include <mln/shaders/shader_defines.hpp>
#include <mln/shaders/shader_source.hpp>

namespace mln {
namespace shaders {

constexpr auto backgroundShaderPrelude = R"(
struct BackgroundPropsUBO {
    float4 color;
    float opacity;
    float pad1;
    float pad2;
    float pad3;
};
)";

template <>
struct ShaderSource<BuiltIn::BackgroundShader, gfx::Backend::Type::D3D11> {
    static constexpr auto name = "BackgroundShader";

    static constexpr std::array<AttributeInfo, 1> attributes{
        AttributeInfo{0, gfx::AttributeDataType::Short2, idBackgroundPosVertexAttribute},
    };
    static constexpr std::array<TextureInfo, 0> textures{};

    static constexpr auto prelude = backgroundShaderPrelude;
    static constexpr auto source = R"(
struct BackgroundDrawableUBO {
    float4x4 mat;
};
cbuffer BackgroundDrawable : CBUFFER(idBackgroundDrawableUBO) { BackgroundDrawableUBO drawable; };
cbuffer BackgroundProps : CBUFFER(idBackgroundPropsUBO) { BackgroundPropsUBO props; };

struct VertexStage {
    int2 position : A0;
};

struct FragmentStage {
    float4 position : SV_Position;
};

FragmentStage vertexMain(VertexStage input) {
    FragmentStage output;
    output.position = mul(drawable.mat, float4(float2(input.position), 0, 1));
    return output;
}

float4 fragmentMain(FragmentStage input) : SV_Target {
#if defined(OVERDRAW_INSPECTOR)
    return float4(1, 1, 1, 1);
#endif
    return props.color * props.opacity;
}
)";
};

} // namespace shaders
} // namespace mln
