#include <mln/shaders/d3d11/common.hpp>
#include <mln/shaders/shader_defines.hpp>

#include <string>

namespace mln {
namespace shaders {

namespace {

constexpr auto helpers = R"(
#define MLN_CAT_(a, b) a##b
#define MLN_CAT(a, b) MLN_CAT_(a, b)
#define CBUFFER(id) register(MLN_CAT(b, id))

// The maximum allowed miter limit is 2.0 at the moment. the extrude normal is stored
// in a byte (-128..127). We scale regular normals up to length 63, but there are also
// "special" normals that have a bigger length (of up to 126 in this case).
#define LINE_NORMAL_SCALE (1.0 / (127 / 2))

// The attribute conveying progress along a line is scaled to [0, 2^15).
#define MAX_LINE_DISTANCE 32767.0

#define SDF_PX 8.0

#define PI 3.141592653589793

// GL `mod` rounds down, HLSL `fmod` rounds toward zero.
float glMod(float x, float y) { return x - y * floor(x / y); }
float2 glMod(float2 x, float2 y) { return x - y * floor(x / y); }
float2 glMod(float2 x, float y) { return x - y * floor(x / y); }

// Unpack a pair of values that have been packed into a single float.
// The packed values are assumed to be 8-bit unsigned integers, and are
// packed like so: packedValue = floor(input[0]) * 256 + input[1],
float2 unpack_float(const float packedValue) {
    const int packedIntValue = int(packedValue);
    const int v0 = packedIntValue / 256;
    return float2(v0, packedIntValue - v0 * 256);
}
float2 unpack_opacity(const float packedOpacity) {
    return float2(float(int(packedOpacity) / 2) / 127.0, glMod(packedOpacity, 2.0));
}
// To minimize the number of attributes needed, we encode a 4-component
// color into a pair of floats (i.e. a vec2) as follows:
// [ floor(color.r * 255) * 256 + color.g * 255, floor(color.b * 255) * 256 + color.a * 255 ]
float4 decode_color(const float2 encoded) {
    return float4(unpack_float(encoded[0]) / 255, unpack_float(encoded[1]) / 255);
}
// Unpack a pair of paint values and interpolate between them.
float unpack_mix_float(const float2 packedValue, const float t) {
    return lerp(packedValue[0], packedValue[1], t);
}
float4 unpack_mix_color(const float4 packedColors, const float t) {
    return lerp(decode_color(float2(packedColors[0], packedColors[1])),
                decode_color(float2(packedColors[2], packedColors[3])), t);
}

// Unpack pattern position
float2 get_pattern_pos(const float2 pixel_coord_upper, const float2 pixel_coord_lower,
                       const float2 pattern_size, const float tile_units_to_pixels, const float2 pos) {
    const float2 offset = glMod(glMod(glMod(pixel_coord_upper, pattern_size) * 256.0, pattern_size) * 256.0 + pixel_coord_lower, pattern_size);
    return (tile_units_to_pixels * pos + offset) / pattern_size;
}

struct GlobalPaintParamsUBO {
    float2 pattern_atlas_texsize;
    float2 units_to_pixels;
    float2 world_size;
    float camera_to_center_distance;
    float symbol_fade_change;
    float aspect_ratio;
    float pixel_ratio;
    float map_zoom;
    float pad1;
};

cbuffer GlobalPaintParams : CBUFFER(idGlobalPaintParamsUBO) {
    GlobalPaintParamsUBO paintParams;
};
)";

void define(std::string& out, const char* name, uint32_t value) {
    out += "#define ";
    out += name;
    out += ' ';
    out += std::to_string(value);
    out += '\n';
}

#define MLN_D3D11_DEFINE(id) define(result, #id, static_cast<uint32_t>(id))

std::string build() {
    std::string result;
    MLN_D3D11_DEFINE(idGlobalPaintParamsUBO);
    MLN_D3D11_DEFINE(idDrawableReservedVertexOnlyUBO);
    MLN_D3D11_DEFINE(idDrawableReservedFragmentOnlyUBO);
    MLN_D3D11_DEFINE(idBackgroundDrawableUBO);
    MLN_D3D11_DEFINE(idBackgroundPropsUBO);
    MLN_D3D11_DEFINE(idCircleDrawableUBO);
    MLN_D3D11_DEFINE(idCircleEvaluatedPropsUBO);
    MLN_D3D11_DEFINE(idClippingMaskUBO);
    MLN_D3D11_DEFINE(idFillDrawableUBO);
    MLN_D3D11_DEFINE(idFillTilePropsUBO);
    MLN_D3D11_DEFINE(idFillEvaluatedPropsUBO);
    MLN_D3D11_DEFINE(idFillExtrusionDrawableUBO);
    MLN_D3D11_DEFINE(idFillExtrusionPropsUBO);
    MLN_D3D11_DEFINE(idLineDrawableUBO);
    MLN_D3D11_DEFINE(idLineTilePropsUBO);
    MLN_D3D11_DEFINE(idLineEvaluatedPropsUBO);
    MLN_D3D11_DEFINE(idRasterDrawableUBO);
    MLN_D3D11_DEFINE(idRasterEvaluatedPropsUBO);
    MLN_D3D11_DEFINE(idSymbolDrawableUBO);
    MLN_D3D11_DEFINE(idSymbolTilePropsUBO);
    MLN_D3D11_DEFINE(idSymbolEvaluatedPropsUBO);
    result += helpers;
    return result;
}

#undef MLN_D3D11_DEFINE

} // namespace

const std::string& d3d11Prelude() {
    static const std::string prelude = build();
    return prelude;
}

} // namespace shaders
} // namespace mln
