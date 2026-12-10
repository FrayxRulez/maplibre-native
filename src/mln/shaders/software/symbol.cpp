#include <mln/shaders/software/symbol.hpp>

#include <mln/shaders/software/common.hpp>

#include <algorithm>
#include <cmath>
#include <new>

namespace mln {
namespace shaders {

namespace {

using namespace software;

using Source = ShaderSource<BuiltIn::SymbolSDFShader, gfx::Backend::Type::Software>;

constexpr auto posOffsetIndex = Source::attributes[0].index;
constexpr auto dataIndex = Source::attributes[1].index;
constexpr auto pixelOffsetIndex = Source::attributes[2].index;
constexpr auto projectedPosIndex = Source::attributes[3].index;
constexpr auto fadeOpacityIndex = Source::attributes[4].index;
constexpr auto opacityIndex = Source::attributes[5].index;
constexpr auto fillColorIndex = Source::attributes[6].index;
constexpr auto haloColorIndex = Source::attributes[7].index;
constexpr auto haloWidthIndex = Source::attributes[8].index;
constexpr auto haloBlurIndex = Source::attributes[9].index;
constexpr auto imageIndex = Source::textures[0].index;

enum Varying : std::size_t {
    TexVarying = 0,
    GammaScaleVarying = 2,
    SizeVarying = 3,
    FadeOpacityVarying = 4,
    OpacityVarying = 5,
    FillColorVarying = 6,
    HaloColorVarying = 10,
    HaloWidthVarying = 14,
    HaloBlurVarying = 15,
    VaryingCount = 16,
};

struct SymbolConstants {
    Mat4 matrix;
    Mat4 label_plane_matrix;
    Mat4 coord_matrix;
    Vec4 fill_color;
    Vec4 halo_color;
    Vec2 texsize;
    Vec2 translation;

    float size_interp;
    float size;
    float fill_color_t;
    float halo_color_t;
    float opacity_t;
    float halo_width_t;
    float halo_blur_t;

    float opacity;
    float halo_width;
    float halo_blur;

    float camera_to_center_distance;
    float symbol_fade_change;
    float aspect_ratio;
    float pixel_ratio;
    float gamma_scale;

    bool is_text_prop;
    bool rotate_symbol;
    bool pitch_with_map;
    bool is_size_zoom_constant;
    bool is_size_feature_constant;
    bool is_offset;
    bool is_along_line;
    bool is_variable_anchor;
    bool is_text;
    bool is_halo;
};
static_assert(sizeof(SymbolConstants) <= maxConstantsSize && alignof(SymbolConstants) <= constantsAlignment);

const void* prepare(const ShaderInputs& inputs, void* storage) {
    const auto paint = paintParams(inputs);
    const auto drawable = inputs.uniform<SymbolDrawableUBO>(idSymbolDrawableUBO);
    const auto tileProps = inputs.uniform<SymbolTilePropsUBO>(idSymbolTilePropsUBO);
    const auto props = inputs.uniform<SymbolEvaluatedPropsUBO>(idSymbolEvaluatedPropsUBO);
    const bool isText = tileProps.is_text != 0;
    return new (storage) SymbolConstants{
        .matrix = drawable.matrix,
        .label_plane_matrix = drawable.label_plane_matrix,
        .coord_matrix = drawable.coord_matrix,
        .fill_color = toVec4(isText ? props.text_fill_color : props.icon_fill_color),
        .halo_color = toVec4(isText ? props.text_halo_color : props.icon_halo_color),
        .texsize = drawable.texsize,
        .translation = drawable.translation,
        .size_interp = drawable.size_t,
        .size = drawable.size,
        .fill_color_t = drawable.fill_color_t,
        .halo_color_t = drawable.halo_color_t,
        .opacity_t = drawable.opacity_t,
        .halo_width_t = drawable.halo_width_t,
        .halo_blur_t = drawable.halo_blur_t,
        .opacity = isText ? props.text_opacity : props.icon_opacity,
        .halo_width = isText ? props.text_halo_width : props.icon_halo_width,
        .halo_blur = isText ? props.text_halo_blur : props.icon_halo_blur,
        .camera_to_center_distance = paint.camera_to_center_distance,
        .symbol_fade_change = paint.symbol_fade_change,
        .aspect_ratio = paint.aspect_ratio,
        .pixel_ratio = paint.pixel_ratio,
        .gamma_scale = tileProps.gamma_scale,
        .is_text_prop = drawable.is_text_prop != 0,
        .rotate_symbol = drawable.rotate_symbol != 0,
        .pitch_with_map = drawable.pitch_with_map != 0,
        .is_size_zoom_constant = drawable.is_size_zoom_constant != 0,
        .is_size_feature_constant = drawable.is_size_feature_constant != 0,
        .is_offset = drawable.is_offset != 0,
        .is_along_line = drawable.is_along_line != 0,
        .is_variable_anchor = drawable.is_variable_anchor != 0,
        .is_text = isText,
        .is_halo = tileProps.is_halo != 0,
    };
}

float symbol_size(const SymbolConstants& symbol, float a_size0, float a_size1, float camera_to_anchor_distance) {
    const float a_size_min = std::floor(a_size0 * 0.5f);
    float size;
    if (!symbol.is_size_zoom_constant && !symbol.is_size_feature_constant) {
        size = mix(a_size_min, a_size1, symbol.size_interp) / 128.0f;
    } else if (symbol.is_size_zoom_constant && !symbol.is_size_feature_constant) {
        size = a_size_min / 128.0f;
    } else {
        size = symbol.size;
    }

    // Counteract part of the scaling of pitched labels in pitched space and unpitched ones in viewport space.
    const float distance_ratio = symbol.pitch_with_map
                                     ? camera_to_anchor_distance / symbol.camera_to_center_distance
                                     : symbol.camera_to_center_distance / camera_to_anchor_distance;
    const float perspective_ratio = clamp(0.5f + 0.5f * distance_ratio, 0.0f, 4.0f);

    if (!symbol.is_offset) {
        size *= perspective_ratio;
    }
    return size;
}

float symbol_rotation(const SymbolConstants& symbol, float x, float y, const Vec4& projectedPoint) {
    if (!symbol.rotate_symbol) {
        return 0.0f;
    }
    // Point labels aligned with the map are horizontal in tile units: measure a short projected horizontal line.
    const auto offsetProjectedPoint = multiply(symbol.matrix, {x + 1.0f, y, 0.0f, 1.0f});
    const float ax = projectedPoint[0] / projectedPoint[3];
    const float ay = projectedPoint[1] / projectedPoint[3];
    const float bx = offsetProjectedPoint[0] / offsetProjectedPoint[3];
    const float by = offsetProjectedPoint[1] / offsetProjectedPoint[3];
    return std::atan2((by - ay) / symbol.aspect_ratio, bx - ax);
}

Vec4 symbol_position(const SymbolConstants& symbol, const Vec4& a_projected_pos, float angle, const Vec2& offset) {
    const float s = std::sin(angle);
    const float c = std::cos(angle);
    const Vec2 rotated{c * offset[0] + s * offset[1], -s * offset[0] + c * offset[1]};
    Vec4 projected_pos{a_projected_pos[0], a_projected_pos[1], 0.0f, 1.0f};
    if (!symbol.is_along_line && !symbol.is_variable_anchor) {
        projected_pos[0] += symbol.translation[0];
        projected_pos[1] += symbol.translation[1];
        if (!symbol.pitch_with_map) {
            projected_pos = multiply(symbol.matrix, projected_pos);
        }
        projected_pos = multiply(symbol.label_plane_matrix, projected_pos);
    }
    const auto position = multiply(symbol.coord_matrix,
                                   {projected_pos[0] / projected_pos[3] + rotated[0],
                                    projected_pos[1] / projected_pos[3] + rotated[1],
                                    0.0f,
                                    1.0f});
    return symbol.pitch_with_map ? multiply(symbol.matrix, {position[0], position[1], 0.0f, 1.0f}) : position;
}

float symbol_fade_opacity(const SymbolConstants& symbol, float a_fade_opacity) {
    const auto fade_opacity = unpack_opacity(a_fade_opacity);
    const float fade_change = fade_opacity[1] > 0.5f ? symbol.symbol_fade_change : -symbol.symbol_fade_change;
    return std::max(0.0f, std::min(1.0f, fade_opacity[0] + fade_change));
}

float symbol_sdf_alpha(
    const SymbolConstants& symbol, float dist, float fontScale, float gamma_scale, float halo_width, float halo_blur) {
    const float EDGE_GAMMA = 0.105f / symbol.pixel_ratio;
    float gamma = EDGE_GAMMA / (fontScale * symbol.gamma_scale);
    float inner_edge = (256.0f - 64.0f) / 256.0f;
    if (symbol.is_halo) {
        gamma = (halo_blur * 1.19f / SDF_PX + EDGE_GAMMA) / (fontScale * symbol.gamma_scale);
        inner_edge = inner_edge + gamma * gamma_scale;
    }

    const float gamma_scaled = gamma * gamma_scale;
    float alpha = smoothstep(inner_edge - gamma_scaled, inner_edge + gamma_scaled, dist);
    if (symbol.is_halo) {
        // The inside of the halo stays clear too, in case the fill is translucent.
        const float halo_edge = (6.0f - halo_width / fontScale) / SDF_PX;
        alpha = std::min(smoothstep(halo_edge - gamma_scaled, halo_edge + gamma_scaled, dist), 1.0f - alpha);
    }
    return alpha;
}

void vertex(const ShaderInputs& inputs, const void* constants, std::size_t index, VertexOut& out) {
    const auto& symbol = *static_cast<const SymbolConstants*>(constants);
    const auto pos_offset = inputs.attribute(posOffsetIndex, index);
    const auto data = inputs.attribute(dataIndex, index);
    const auto pixeloffset = inputs.attribute(pixelOffsetIndex, index);
    const auto projected_pos = inputs.attribute(projectedPosIndex, index);
    const float fade_opacity = inputs.attribute(fadeOpacityIndex, index)[0];

    const float x = pos_offset[0] + symbol.translation[0];
    const float y = pos_offset[1] + symbol.translation[1];
    const auto projectedPoint = multiply(symbol.matrix, {x, y, 0.0f, 1.0f});
    const float size = symbol_size(symbol, data[2], data[3], projectedPoint[3]);
    const float fontScale = symbol.is_text_prop ? size / 24.0f : size;
    const float angle = -projected_pos[2] + symbol_rotation(symbol, x, y, projectedPoint);
    const Vec2 offset{pos_offset[2] / 32.0f * fontScale + pixeloffset[0],
                      pos_offset[3] / 32.0f * fontScale + pixeloffset[1]};

    out.position = symbol_position(symbol, projected_pos, angle, offset);
    setVaryings<TexVarying>(out, Vec2{data[0] / symbol.texsize[0], data[1] / symbol.texsize[1]});
    setVaryings<GammaScaleVarying>(
        out, std::array<float, 3>{out.position[3], size, symbol_fade_opacity(symbol, fade_opacity)});
    setVarying<OpacityVarying>(out, propertyValue(inputs, opacityIndex, index, symbol.opacity_t, symbol.opacity));
    setVaryings<FillColorVarying>(out,
                                  propertyColor(inputs, fillColorIndex, index, symbol.fill_color_t, symbol.fill_color));
    setVaryings<HaloColorVarying>(out,
                                  propertyColor(inputs, haloColorIndex, index, symbol.halo_color_t, symbol.halo_color));
    setVarying<HaloWidthVarying>(
        out, propertyValue(inputs, haloWidthIndex, index, symbol.halo_width_t, symbol.halo_width));
    setVarying<HaloBlurVarying>(out,
                                propertyValue(inputs, haloBlurIndex, index, symbol.halo_blur_t, symbol.halo_blur));
}

Vec4 fragment(const ShaderInputs& inputs, const void* constants, const float* varyings) {
    const auto& symbol = *static_cast<const SymbolConstants*>(constants);
    const float gamma_scale = varyings[GammaScaleVarying];
    const float size = varyings[SizeVarying];
    const float fontScale = symbol.is_text ? size / 24.0f : size;

    const float dist = inputs.sample(imageIndex, varyings[TexVarying], varyings[TexVarying + 1])[3];
    const float alpha = symbol_sdf_alpha(
        symbol, dist, fontScale, gamma_scale, varyings[HaloWidthVarying], varyings[HaloBlurVarying]);
    const auto color = symbol.is_halo ? varying4<HaloColorVarying>(varyings) : varying4<FillColorVarying>(varyings);
    return scale(color, alpha * varyings[OpacityVarying] * varyings[FadeOpacityVarying]);
}

} // namespace

const software::Program ShaderSource<BuiltIn::SymbolSDFShader, gfx::Backend::Type::Software>::program{
    .prepare = prepare,
    .vertex = vertex,
    .fragment = fragment,
    .varyings = VaryingCount,
};

} // namespace shaders
} // namespace mln
