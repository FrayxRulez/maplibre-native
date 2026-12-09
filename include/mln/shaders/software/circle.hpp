#pragma once

#include <mln/shaders/circle_layer_ubo.hpp>
#include <mln/shaders/shader_defines.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/shaders/software/shader_program.hpp>

#include <array>

namespace mln {
namespace shaders {

/// Ported from the GL program (Direct3D 11 has none), with the attribute locations of its shader info.
template <>
struct ShaderSource<BuiltIn::CircleShader, gfx::Backend::Type::Software> {
    static constexpr auto name = "CircleShader";

    static constexpr std::array<AttributeInfo, 8> attributes{
        AttributeInfo{0, gfx::AttributeDataType::Short2, idCirclePosVertexAttribute},
        AttributeInfo{1, gfx::AttributeDataType::Float4, idCircleColorVertexAttribute},
        AttributeInfo{2, gfx::AttributeDataType::Float2, idCircleRadiusVertexAttribute},
        AttributeInfo{3, gfx::AttributeDataType::Float2, idCircleBlurVertexAttribute},
        AttributeInfo{4, gfx::AttributeDataType::Float2, idCircleOpacityVertexAttribute},
        AttributeInfo{5, gfx::AttributeDataType::Float4, idCircleStrokeColorVertexAttribute},
        AttributeInfo{6, gfx::AttributeDataType::Float2, idCircleStrokeWidthVertexAttribute},
        AttributeInfo{7, gfx::AttributeDataType::Float2, idCircleStrokeOpacityVertexAttribute},
    };
    static constexpr std::array<TextureInfo, 0> textures{};

    static const software::Program program;
};

} // namespace shaders
} // namespace mln
