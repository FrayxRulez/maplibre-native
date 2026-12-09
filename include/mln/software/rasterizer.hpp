#pragma once

#include <mln/gfx/color_mode.hpp>
#include <mln/gfx/cull_face_mode.hpp>
#include <mln/gfx/depth_mode.hpp>
#include <mln/gfx/gfx_types.hpp>
#include <mln/gfx/scissor_rect.hpp>
#include <mln/gfx/stencil_mode.hpp>
#include <mln/shaders/shader_defines.hpp>
#include <mln/software/texture2d.hpp>
#include <mln/util/color.hpp>
#include <mln/util/size.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <type_traits>
#include <vector>

namespace mln {
namespace software {

/// Resource slots of a program, numbered by the ids in the shader definitions.
constexpr std::size_t maxUniformSlots = shaders::maxUBOCountPerShader;
constexpr std::size_t maxAttributes = shaders::maxAttributeCountPerShader;
constexpr std::size_t maxTextures = shaders::maxTextureCountPerShader;

/// Floats a vertex passes to its fragments; LineSDF, SymbolSDF and Circle use 16.
constexpr std::size_t maxVaryings = 16;

/// Size and alignment of the constants a program prepares once per draw.
constexpr std::size_t maxConstantsSize = 1024;
constexpr std::size_t constantsAlignment = 16;

/// GLSL `smoothstep`: t = clamp((x - edge0) / (edge1 - edge0), 0, 1); t * t * (3 - 2 * t). A NaN ratio gives 0.
inline float smoothstep(float edge0, float edge1, float x) noexcept {
    const float ratio = (x - edge0) / (edge1 - edge0);
    const float t = ratio > 0.0f ? (ratio < 1.0f ? ratio : 1.0f) : 0.0f;
    return t * t * (3.0f - 2.0f * t);
}

/// A render target view: premultiplied RGBA8 color with rows top to bottom, and optional depth and stencil, each
/// holding `size.width * size.height` elements. The owner of the storage keeps it alive and sized while drawing.
struct Framebuffer {
    Size size;
    uint8_t* color = nullptr;
    float* depth = nullptr;
    uint8_t* stencil = nullptr;
};

/// A vertex attribute as bound for a draw.
struct AttributeStream {
    /// The vertex buffer and its actual length in bytes: every read is checked against it.
    const uint8_t* data = nullptr;
    std::size_t size = 0;
    /// Bytes from a vertex to the next one, and from the start of a vertex to the attribute.
    uint32_t stride = 0;
    uint32_t offset = 0;
    /// Added to the vertex number of every read, as the binding's vertex offset.
    std::size_t vertexOffset = 0;
    /// The element type and its whole size in bytes, `gfx::VertexAttribute::getStrideOf(type)`.
    gfx::AttributeDataType type = gfx::AttributeDataType::Invalid;
    std::size_t elementSize = 0;
    /// False when the program reads this property from a uniform buffer; a bound attribute without data reads zero.
    bool bound = false;
};

/// The resources bound for a draw, read by the program's stages.
struct ShaderInputs {
    std::array<const uint8_t*, maxUniformSlots> uniforms{};
    std::array<std::size_t, maxUniformSlots> uniformSizes{};
    std::array<AttributeStream, maxAttributes> attributes{};
    std::array<const Texture2D*, maxTextures> textures{};

    /// A copy of the uniform buffer bound to the slot. Bytes past the end of the buffer, or of a missing one, read zero.
    template <typename T>
    T uniform(std::size_t slot) const noexcept {
        static_assert(std::is_trivially_copyable_v<T>);
        T result{};
        if (slot < uniforms.size() && uniforms[slot]) {
            std::memcpy(&result, uniforms[slot], std::min(sizeof(T), uniformSizes[slot]));
        }
        return result;
    }

    /// The attribute of a vertex converted to floats as a GPU input assembler would: integers keep their values and
    /// normalized types map to [0, 1]. Missing components, unbound attributes and reads outside the buffer give zero.
    std::array<float, 4> attribute(std::size_t index, std::size_t vertex) const noexcept;

    /// Sample a texture; a missing one reads zero.
    std::array<float, 4> sample(std::size_t index, float u, float v) const noexcept {
        return (index < textures.size() && textures[index]) ? textures[index]->sample(u, v) : std::array<float, 4>{};
    }
};

struct VertexOut {
    /// Clip space position.
    std::array<float, 4> position{};
    std::array<float, maxVaryings> varyings{};
};

/// A shader program in C++.
struct Program {
    /// Optional, called once per draw before any vertex: construct the constants the stages read, usually copies of
    /// uniform buffers, in `storage` (`maxConstantsSize` bytes aligned to `constantsAlignment`) and return them. The
    /// constants type must be trivially destructible.
    const void* (*prepare)(const ShaderInputs&, void* storage) = nullptr;
    /// Computes the clip space position and the varyings of a vertex.
    void (*vertex)(const ShaderInputs&, const void* constants, std::size_t vertex, VertexOut&) = nullptr;
    /// Returns the premultiplied color of a fragment from its perspective-correct varyings. It may be null only for
    /// draws that write no color.
    std::array<float, 4> (*fragment)(const ShaderInputs&, const void* constants, const float* varyings) = nullptr;
    /// The number of varyings, up to `maxVaryings`.
    uint32_t varyings = 0;
};

/// The fixed-function state of a draw, as the engine gives it.
struct DrawState {
    gfx::ColorMode color = gfx::ColorMode::unblended();
    gfx::DepthMode depth = gfx::DepthMode::disabled();
    gfx::StencilMode stencil = gfx::StencilMode::disabled();
    gfx::CullFaceMode cull = gfx::CullFaceMode::disabled();
    /// Target pixels with a top-left origin; an empty rectangle is the whole target.
    gfx::ScissorRect scissor{.x = 0, .y = 0, .width = 0, .height = 0};
};

/// One indexed segment.
struct DrawCall {
    /// Triangles or Lines; other modes draw nothing.
    gfx::DrawModeType mode = gfx::DrawModeType::Triangles;
    /// The index buffer and its actual length in indices.
    const uint16_t* indices = nullptr;
    std::size_t indexCount = 0;
    /// The first index of the segment, its number of indices, and the vertex number added to each index.
    std::size_t indexOffset = 0;
    std::size_t indexLength = 0;
    std::size_t baseVertex = 0;
    /// The number of vertices the bound attributes hold: a primitive with a larger vertex number is skipped.
    std::size_t vertexCount = 0;
};

/// A vertex after the vertex stage and the viewport transform, kept in the rasterizer's scratch storage.
struct ShadedVertex {
    /// The varyings are divided by w, for perspective-correct interpolation.
    VertexOut out;
    /// Target pixels, rows growing downwards.
    double x = 0.0;
    double y = 0.0;
    float depth = 0.0f;
    float invW = 0.0f;
    bool valid = false;
};

/// Draws indexed triangles and 1 pixel lines with Direct3D 11 semantics: pixel centers, the top-left fill rule,
/// perspective-correct varyings, scissor, depth and stencil tests, and replace or premultiplied source-over blending.
/// Each renderer owns one: it is not thread-safe, and it reuses its scratch storage across draws.
class Rasterizer {
public:
    /// Clear the given attachments of the whole target.
    static void clear(const Framebuffer&,
                      const std::optional<Color>& color,
                      const std::optional<float>& depth,
                      const std::optional<int32_t>& stencil) noexcept;

    /// Draw a segment. Invalid primitives are skipped, and so is a draw with an unsupported mode or blend function.
    void draw(const Framebuffer&, const DrawState&, const Program&, const ShaderInputs&, const DrawCall&);

private:
    std::vector<ShadedVertex> vertices;
};

} // namespace software
} // namespace mln
