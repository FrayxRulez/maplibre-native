#pragma once

#include <mln/shaders/background_layer_ubo.hpp>
#include <mln/shaders/circle_layer_ubo.hpp>
#include <mln/shaders/fill_layer_ubo.hpp>
#include <mln/shaders/layer_ubo.hpp>
#include <mln/shaders/line_layer_ubo.hpp>
#include <mln/shaders/qrhi/shader_program.hpp>
#include <mln/shaders/shader_defines.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/shaders/software/background.hpp>
#include <mln/shaders/software/circle.hpp>
#include <mln/shaders/software/clipping_mask.hpp>
#include <mln/shaders/software/fill.hpp>
#include <mln/shaders/software/line.hpp>
#include <mln/shaders/software/symbol.hpp>
#include <mln/shaders/symbol_layer_ubo.hpp>

#include <array>

namespace mln {
namespace shaders {

static_assert(idGlobalPaintParamsUBO == 0 && idBackgroundDrawableUBO == 1 && idBackgroundPropsUBO == 3 &&
                  idCircleDrawableUBO == 1 && idCircleEvaluatedPropsUBO == 3 && idClippingMaskUBO == 1 &&
                  idFillDrawableUBO == 1 && idFillEvaluatedPropsUBO == 4 && idLineDrawableUBO == 1 &&
                  idLineTilePropsUBO == 2 && idLineEvaluatedPropsUBO == 3 && idSymbolDrawableUBO == 1 &&
                  idSymbolTilePropsUBO == 2 && idSymbolEvaluatedPropsUBO == 3,
              "src/mln/shaders/qrhi/common.glsl repeats these bindings");

/// The baked `:/shaders/maplibre/<stem>` stages read the attributes and textures of the software programs.
template <BuiltIn ID>
struct QRhiShaderSource {
    using Reference = ShaderSource<ID, gfx::Backend::Type::Software>;
    static constexpr auto name = Reference::name;
    static constexpr const auto& attributes = Reference::attributes;
    static constexpr const auto& textures = Reference::textures;
    static constexpr qrhi::UniformBlockInfo globalBlock{idGlobalPaintParamsUBO, sizeof(GlobalPaintParamsUBO)};
};

template <>
struct ShaderSource<BuiltIn::BackgroundShader, gfx::Backend::Type::QRhi>
    : QRhiShaderSource<BuiltIn::BackgroundShader> {
    static constexpr auto stem = "background";
    static constexpr std::array uniformBlocks{
        globalBlock,
        qrhi::UniformBlockInfo{idBackgroundDrawableUBO, sizeof(BackgroundDrawableUBO)},
        qrhi::UniformBlockInfo{idBackgroundPropsUBO, sizeof(BackgroundPropsUBO)},
    };
};

template <>
struct ShaderSource<BuiltIn::ClippingMaskProgram, gfx::Backend::Type::QRhi>
    : QRhiShaderSource<BuiltIn::ClippingMaskProgram> {
    static constexpr auto stem = "clipping_mask";
    static constexpr std::array uniformBlocks{
        qrhi::UniformBlockInfo{idClippingMaskUBO, sizeof(ClipUBO)},
    };
};

template <>
struct ShaderSource<BuiltIn::CircleShader, gfx::Backend::Type::QRhi> : QRhiShaderSource<BuiltIn::CircleShader> {
    static constexpr auto stem = "circle";
    static constexpr std::array uniformBlocks{
        globalBlock,
        qrhi::UniformBlockInfo{idCircleDrawableUBO, sizeof(CircleDrawableUBO)},
        qrhi::UniformBlockInfo{idCircleEvaluatedPropsUBO, sizeof(CircleEvaluatedPropsUBO)},
    };
};

template <>
struct ShaderSource<BuiltIn::FillShader, gfx::Backend::Type::QRhi> : QRhiShaderSource<BuiltIn::FillShader> {
    static constexpr auto stem = "fill";
    static constexpr std::array uniformBlocks{
        globalBlock,
        qrhi::UniformBlockInfo{idFillDrawableUBO, sizeof(FillDrawableUBO)},
        qrhi::UniformBlockInfo{idFillEvaluatedPropsUBO, sizeof(FillEvaluatedPropsUBO)},
    };
};

template <>
struct ShaderSource<BuiltIn::FillOutlineShader, gfx::Backend::Type::QRhi>
    : QRhiShaderSource<BuiltIn::FillOutlineShader> {
    static constexpr auto stem = "fill_outline";
    static constexpr std::array uniformBlocks{
        globalBlock,
        qrhi::UniformBlockInfo{idFillDrawableUBO, sizeof(FillOutlineDrawableUBO)},
        qrhi::UniformBlockInfo{idFillEvaluatedPropsUBO, sizeof(FillEvaluatedPropsUBO)},
    };
};

template <>
struct ShaderSource<BuiltIn::LineShader, gfx::Backend::Type::QRhi> : QRhiShaderSource<BuiltIn::LineShader> {
    static constexpr auto stem = "line";
    static constexpr std::array uniformBlocks{
        globalBlock,
        qrhi::UniformBlockInfo{idLineDrawableUBO, sizeof(LineDrawableUBO)},
        qrhi::UniformBlockInfo{idLineEvaluatedPropsUBO, sizeof(LineEvaluatedPropsUBO)},
    };
};

template <>
struct ShaderSource<BuiltIn::LineSDFShader, gfx::Backend::Type::QRhi> : QRhiShaderSource<BuiltIn::LineSDFShader> {
    static constexpr auto stem = "line_sdf";
    static constexpr std::array uniformBlocks{
        globalBlock,
        qrhi::UniformBlockInfo{idLineDrawableUBO, sizeof(LineSDFDrawableUBO)},
        qrhi::UniformBlockInfo{idLineTilePropsUBO, sizeof(LineSDFTilePropsUBO)},
        qrhi::UniformBlockInfo{idLineEvaluatedPropsUBO, sizeof(LineEvaluatedPropsUBO)},
    };
};

template <>
struct ShaderSource<BuiltIn::SymbolSDFShader, gfx::Backend::Type::QRhi>
    : QRhiShaderSource<BuiltIn::SymbolSDFShader> {
    static constexpr auto stem = "symbol_sdf";
    static constexpr std::array uniformBlocks{
        globalBlock,
        qrhi::UniformBlockInfo{idSymbolDrawableUBO, sizeof(SymbolDrawableUBO)},
        qrhi::UniformBlockInfo{idSymbolTilePropsUBO, sizeof(SymbolTilePropsUBO)},
        qrhi::UniformBlockInfo{idSymbolEvaluatedPropsUBO, sizeof(SymbolEvaluatedPropsUBO)},
    };
};

} // namespace shaders
} // namespace mln
