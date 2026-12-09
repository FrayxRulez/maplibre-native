#pragma once

#include <mln/shaders/shader_defines.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/shaders/software/shader_program.hpp>
#include <mln/shaders/symbol_layer_ubo.hpp>

#include <array>

namespace mln {
namespace shaders {

/// Signed distance field glyphs and icons, one vertex per quad corner as the non-instanced Direct3D 11 program. The
/// engine draws a halo pass before the fill pass of the same symbols.
template <>
struct ShaderSource<BuiltIn::SymbolSDFShader, gfx::Backend::Type::Software> {
    static constexpr auto name = "SymbolSDFShader";

    static constexpr std::array<AttributeInfo, 10> attributes{
        AttributeInfo{0, gfx::AttributeDataType::Short4, idSymbolPosOffsetAttribute},
        AttributeInfo{1, gfx::AttributeDataType::UShort4, idSymbolDataAttribute},
        AttributeInfo{2, gfx::AttributeDataType::Short4, idSymbolPixelOffsetAttribute},
        AttributeInfo{3, gfx::AttributeDataType::Float3, idSymbolProjectedPosAttribute},
        AttributeInfo{4, gfx::AttributeDataType::Float, idSymbolFadeOpacityAttribute},
        AttributeInfo{5, gfx::AttributeDataType::Float2, idSymbolOpacityAttribute},
        AttributeInfo{6, gfx::AttributeDataType::Float4, idSymbolColorAttribute},
        AttributeInfo{7, gfx::AttributeDataType::Float4, idSymbolHaloColorAttribute},
        AttributeInfo{8, gfx::AttributeDataType::Float2, idSymbolHaloWidthAttribute},
        AttributeInfo{9, gfx::AttributeDataType::Float2, idSymbolHaloBlurAttribute},
    };
    static constexpr std::array<TextureInfo, 1> textures{
        TextureInfo{0, idSymbolImageTexture},
    };

    static const software::Program program;
};

} // namespace shaders
} // namespace mln
