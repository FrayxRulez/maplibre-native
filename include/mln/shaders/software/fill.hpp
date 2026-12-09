#pragma once

#include <mln/shaders/fill_layer_ubo.hpp>
#include <mln/shaders/shader_defines.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/shaders/software/shader_program.hpp>

#include <array>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::FillShader, gfx::Backend::Type::Software> {
    static constexpr auto name = "FillShader";

    static constexpr std::array<AttributeInfo, 3> attributes{
        AttributeInfo{0, gfx::AttributeDataType::Short2, idFillPosVertexAttribute},
        AttributeInfo{1, gfx::AttributeDataType::Float4, idFillColorVertexAttribute},
        AttributeInfo{2, gfx::AttributeDataType::Float2, idFillOpacityVertexAttribute},
    };
    static constexpr std::array<TextureInfo, 0> textures{};

    static const software::Program program;
};

/// Drawn as line lists, which the rasterizer draws 1 px wide whatever width the layer asks for, as Direct3D 11.
template <>
struct ShaderSource<BuiltIn::FillOutlineShader, gfx::Backend::Type::Software> {
    static constexpr auto name = "FillOutlineShader";

    static constexpr std::array<AttributeInfo, 3> attributes{
        AttributeInfo{0, gfx::AttributeDataType::Short2, idFillPosVertexAttribute},
        AttributeInfo{1, gfx::AttributeDataType::Float4, idFillOutlineColorVertexAttribute},
        AttributeInfo{2, gfx::AttributeDataType::Float2, idFillOpacityVertexAttribute},
    };
    static constexpr std::array<TextureInfo, 0> textures{};

    static const software::Program program;
};

} // namespace shaders
} // namespace mln
