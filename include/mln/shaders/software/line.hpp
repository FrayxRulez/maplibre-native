#pragma once

#include <mln/shaders/line_layer_ubo.hpp>
#include <mln/shaders/shader_defines.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/shaders/software/shader_program.hpp>

#include <array>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::LineShader, gfx::Backend::Type::Software> {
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

    static const software::Program program;
};

/// Dashed lines: the dash atlas holds a signed distance field in its alpha channel.
template <>
struct ShaderSource<BuiltIn::LineSDFShader, gfx::Backend::Type::Software> {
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

    static const software::Program program;
};

} // namespace shaders
} // namespace mln
