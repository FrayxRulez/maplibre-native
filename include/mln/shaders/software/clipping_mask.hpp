#pragma once

#include <mln/shaders/shader_defines.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/shaders/software/shader_program.hpp>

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

/// Draws a tile quad into the stencil buffer; it writes no color, so it has no fragment stage.
template <>
struct ShaderSource<BuiltIn::ClippingMaskProgram, gfx::Backend::Type::Software> {
    static constexpr auto name = "ClippingMaskProgram";

    static constexpr std::array<AttributeInfo, 1> attributes{
        AttributeInfo{0, gfx::AttributeDataType::Short2, idClippingMaskPosVertexAttribute},
    };
    static constexpr std::array<TextureInfo, 0> textures{};

    static const software::Program program;
};

} // namespace shaders
} // namespace mln
