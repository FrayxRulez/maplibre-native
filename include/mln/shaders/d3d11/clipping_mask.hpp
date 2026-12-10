#pragma once

#include <mln/shaders/d3d11/shader_program.hpp>
#include <mln/shaders/shader_defines.hpp>
#include <mln/shaders/shader_source.hpp>

#include <array>
#include <cstdint>

namespace mln {
namespace shaders {

struct alignas(16) ClipUBO {
    /*  0 */ std::array<float, 4 * 4> matrix;
    /* 64 */ std::uint32_t stencil_ref;
    /* 68 */ float pad1;
    /* 72 */ float pad2;
    /* 76 */ float pad3;
    /* 80 */
};
static_assert(sizeof(ClipUBO) == 5 * 16);

template <>
struct ShaderSource<BuiltIn::ClippingMaskProgram, gfx::Backend::Type::D3D11> {
    static constexpr auto name = "ClippingMaskProgram";

    static constexpr std::array<AttributeInfo, 1> attributes{
        AttributeInfo{0, gfx::AttributeDataType::Short2, idClippingMaskPosVertexAttribute},
    };
    static constexpr std::array<TextureInfo, 0> textures{};

    static constexpr auto prelude = "";
    static constexpr auto source = R"(
struct ClipUBO {
    float4x4 mat;
    uint stencil_ref;
    float pad1;
    float pad2;
    float pad3;
};
#if !defined(PROJECTION_GLOBE)
cbuffer Clip : CBUFFER(idClippingMaskUBO) { ClipUBO clip; };
#endif

struct VertexStage {
    int2 position : A0;
};

struct FragmentStage {
    float4 position : SV_Position;
};

FragmentStage vertexMain(VertexStage input) {
    FragmentStage output;
#if defined(PROJECTION_GLOBE)
    output.position = projectTileWithPoles(float2(input.position));
#else
    output.position = mul(clip.mat, float4(float2(input.position), 0, 1));
#endif
    return output;
}

float4 fragmentMain(FragmentStage input) : SV_Target {
    return float4(1, 1, 1, 1);
}
)";
};

} // namespace shaders
} // namespace mln
