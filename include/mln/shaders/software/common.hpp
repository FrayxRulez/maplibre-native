#pragma once

#include <mln/shaders/layer_ubo.hpp>
#include <mln/software/rasterizer.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace mln {
namespace software {

/// The helpers of the programs ported from the GL and Direct3D 11 shaders, with GLSL semantics.

using Vec2 = std::array<float, 2>;
using Vec4 = std::array<float, 4>;
/// Column-major, as the engine's uniform buffers hold matrices.
using Mat4 = std::array<float, 16>;

// The maximum allowed miter limit is 2.0 at the moment. the extrude normal is stored
// in a byte (-128..127). We scale regular normals up to length 63, but there are also
// "special" normals that have a bigger length (of up to 126 in this case).
constexpr float LINE_NORMAL_SCALE = 1.0f / (127 / 2);

// The attribute conveying progress along a line is scaled to [0, 2^15).
constexpr float MAX_LINE_DISTANCE = 32767.0f;

constexpr float SDF_PX = 8.0f;

constexpr float PI = 3.141592653589793f;

/// GLSL `m * v`.
inline Vec4 multiply(const Mat4& m, const Vec4& v) noexcept {
    Vec4 result;
    for (std::size_t row = 0; row < 4; ++row) {
        result[row] = m[row] * v[0] + m[4 + row] * v[1] + m[8 + row] * v[2] + m[12 + row] * v[3];
    }
    return result;
}

/// GLSL `int(x)`: truncation, with NaN and out-of-range values defined (zero and the nearest limit).
inline int32_t toInt(float x) noexcept {
    if (std::isnan(x)) {
        return 0;
    }
    return x >= 2147483520.0f ? 2147483520 : x <= -2147483520.0f ? -2147483520 : static_cast<int32_t>(x);
}

/// GLSL `mod`, which rounds down.
inline float glMod(float x, float y) noexcept {
    return x - y * std::floor(x / y);
}

inline float clamp(float x, float minValue, float maxValue) noexcept {
    return x < minValue ? minValue : (x > maxValue ? maxValue : x);
}

inline float mix(float x, float y, float a) noexcept {
    return x * (1.0f - a) + y * a;
}

inline Vec4 mix(const Vec4& x, const Vec4& y, float a) noexcept {
    return {mix(x[0], y[0], a), mix(x[1], y[1], a), mix(x[2], y[2], a), mix(x[3], y[3], a)};
}

/// Unpack a pair of values that have been packed into a single float.
/// The packed values are assumed to be 8-bit unsigned integers, and are
/// packed like so: packedValue = floor(input[0]) * 256 + input[1],
inline Vec2 unpack_float(float packedValue) noexcept {
    const int32_t packedIntValue = toInt(packedValue);
    const int32_t v0 = packedIntValue / 256;
    return {static_cast<float>(v0), static_cast<float>(packedIntValue - v0 * 256)};
}

inline Vec2 unpack_opacity(float packedOpacity) noexcept {
    return {static_cast<float>(toInt(packedOpacity) / 2) / 127.0f, glMod(packedOpacity, 2.0f)};
}

/// To minimize the number of attributes needed, we encode a 4-component
/// color into a pair of floats (i.e. a vec2) as follows:
/// [ floor(color.r * 255) * 256 + color.g * 255, floor(color.b * 255) * 256 + color.a * 255 ]
inline Vec4 decode_color(const Vec2& encoded) noexcept {
    const auto rg = unpack_float(encoded[0]);
    const auto ba = unpack_float(encoded[1]);
    return {rg[0] / 255.0f, rg[1] / 255.0f, ba[0] / 255.0f, ba[1] / 255.0f};
}

/// Unpack a pair of paint values and interpolate between them.
inline float unpack_mix_float(const Vec2& packedValue, float t) noexcept {
    return mix(packedValue[0], packedValue[1], t);
}

inline Vec4 unpack_mix_color(const Vec4& packedColors, float t) noexcept {
    return mix(decode_color({packedColors[0], packedColors[1]}), decode_color({packedColors[2], packedColors[3]}), t);
}

inline Vec4 toVec4(const Color& color) noexcept {
    return {color.r, color.g, color.b, color.a};
}

inline Vec4 scale(const Vec4& v, float s) noexcept {
    return {v[0] * s, v[1] * s, v[2] * s, v[3] * s};
}

inline float length(float x, float y) noexcept {
    return std::sqrt(x * x + y * y);
}

/// Whether the program variant reads the attribute; otherwise the property is passed as a uniform.
inline bool hasAttribute(const ShaderInputs& inputs, std::size_t index) noexcept {
    return index < inputs.attributes.size() && inputs.attributes[index].bound;
}

/// A data-driven float property of a vertex: its zoom-interpolated attribute when the program variant reads one, the
/// evaluated uniform otherwise, as the `HAS_UNIFORM_u_*` branches of the GL and Direct3D 11 programs.
inline float propertyValue(
    const ShaderInputs& inputs, std::size_t index, std::size_t vertex, float t, float uniform) noexcept {
    if (!hasAttribute(inputs, index)) {
        return uniform;
    }
    const auto packed = inputs.attribute(index, vertex);
    return unpack_mix_float({packed[0], packed[1]}, t);
}

/// A data-driven color property of a vertex, premultiplied, chosen as `propertyValue`.
inline Vec4 propertyColor(
    const ShaderInputs& inputs, std::size_t index, std::size_t vertex, float t, const Vec4& uniform) noexcept {
    return hasAttribute(inputs, index) ? unpack_mix_color(inputs.attribute(index, vertex), t) : uniform;
}

/// Write consecutive varyings, starting at `Offset`.
template <std::size_t Offset, std::size_t N>
inline void setVaryings(VertexOut& out, const std::array<float, N>& values) noexcept {
    static_assert(Offset + N <= maxVaryings);
    std::copy(values.begin(), values.end(), out.varyings.begin() + Offset);
}

template <std::size_t Offset>
inline void setVarying(VertexOut& out, float value) noexcept {
    static_assert(Offset < maxVaryings);
    out.varyings[Offset] = value;
}

/// Read four consecutive varyings, starting at `Offset`.
template <std::size_t Offset>
inline Vec4 varying4(const float* varyings) noexcept {
    static_assert(Offset + 4 <= maxVaryings);
    return {varyings[Offset], varyings[Offset + 1], varyings[Offset + 2], varyings[Offset + 3]};
}

/// The global paint parameters every program may read.
inline shaders::GlobalPaintParamsUBO paintParams(const ShaderInputs& inputs) noexcept {
    return inputs.uniform<shaders::GlobalPaintParamsUBO>(shaders::idGlobalPaintParamsUBO);
}

} // namespace software
} // namespace mln
