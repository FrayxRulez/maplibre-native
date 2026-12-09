#pragma once

#include <mln/shaders/background_layer_ubo.hpp>
#include <mln/shaders/shader_defines.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/shaders/software/shader_program.hpp>

#include <array>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::BackgroundShader, gfx::Backend::Type::Software> {
    static constexpr auto name = "BackgroundShader";

    static constexpr std::array<AttributeInfo, 1> attributes{
        AttributeInfo{0, gfx::AttributeDataType::Short2, idBackgroundPosVertexAttribute},
    };
    static constexpr std::array<TextureInfo, 0> textures{};

    static const software::Program program;
};

} // namespace shaders
} // namespace mln
