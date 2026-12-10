#pragma once

#include <mln/shaders/d3d11/shader_program.hpp>
#include <mln/shaders/shader_defines.hpp>
#include <mln/shaders/shader_source.hpp>

namespace mln {
namespace shaders {

/// Writes the planet surface into the depth buffer so 3D geometry behind the horizon is hidden.
template <>
struct ShaderSource<BuiltIn::GlobeDepthShader, gfx::Backend::Type::D3D11> {
    static constexpr auto name = "GlobeDepthShader";

    static constexpr std::array<AttributeInfo, 1> attributes{
        AttributeInfo{0, gfx::AttributeDataType::Short2, idGlobeDepthPosVertexAttribute},
    };
    static constexpr std::array<TextureInfo, 0> textures{};

    static constexpr auto prelude = "";
    static constexpr auto source = R"(
struct VertexStage {
    int2 position : A0;
};

struct FragmentStage {
    float4 position : SV_Position;
};

FragmentStage vertexMain(VertexStage input) {
    FragmentStage output;
    output.position = projectTileFor3D(float2(input.position), 0.0);
    output.position.z = (output.position.z + output.position.w) * 0.5;
    return output;
}

float4 fragmentMain(FragmentStage input) : SV_Target {
    return float4(0, 0, 0, 0);
}
)";
};

} // namespace shaders
} // namespace mln
