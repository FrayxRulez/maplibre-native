#include <mln/software/rasterizer.hpp>

#include <cmath>
#include <limits>
#include <utility>

namespace mln {
namespace software {

namespace {

constexpr int64_t subpixelScale = 16;
constexpr int64_t subpixelHalf = subpixelScale / 2;

// Farther vertices are rejected: the 1/16 pixel edge functions of the rest fit in 64 bits.
constexpr double guardBand = 33554432.0;

constexpr double minW = 1e-6;

enum class BlendKind : uint8_t {
    Replace,
    SourceOver,
};

struct StencilTestVisitor {
    gfx::StencilFunctionType func = gfx::StencilFunctionType::Always;
    uint8_t readMask = 0xFF;

    template <gfx::StencilFunctionType F>
    void operator()(const gfx::StencilMode::SimpleTest<F>&) {
        func = F;
        readMask = 0xFF;
    }

    template <gfx::StencilFunctionType F>
    void operator()(const gfx::StencilMode::MaskedTest<F>& test) {
        func = F;
        readMask = static_cast<uint8_t>(test.mask);
    }
};

struct FragmentState {
    BlendKind blend = BlendKind::Replace;
    bool writeColor = false;
    std::array<bool, 4> colorMask{};

    bool depthTest = false;
    bool depthWrite = false;
    gfx::DepthFunctionType depthFunc = gfx::DepthFunctionType::Always;
    float depthMin = 0.0f;
    float depthMax = 1.0f;

    bool stencilTest = false;
    gfx::StencilFunctionType stencilFunc = gfx::StencilFunctionType::Always;
    uint8_t stencilRef = 0;
    uint8_t stencilReadMask = 0xFF;
    uint8_t stencilWriteMask = 0;
    gfx::StencilOpType stencilFail = gfx::StencilOpType::Keep;
    gfx::StencilOpType stencilDepthFail = gfx::StencilOpType::Keep;
    gfx::StencilOpType stencilPass = gfx::StencilOpType::Keep;

    // Every covered pixel only gets the stencil ref, as the tile clipping masks draw: spans are filled directly.
    bool stencilFill = false;
};

// The pixels a draw may touch: [left, right) x [top, bottom), nonempty and inside the target.
struct ClipRect {
    int32_t left = 0;
    int32_t top = 0;
    int32_t right = 0;
    int32_t bottom = 0;
};

struct DrawContext {
    const Framebuffer& framebuffer;
    const FragmentState& state;
    const ClipRect& clip;
    const Program& program;
    const ShaderInputs& inputs;
    const void* constants;
    uint32_t varyings;
};

float clamp01(float value) noexcept {
    return value > 0.0f ? (value < 1.0f ? value : 1.0f) : 0.0f;
}

uint8_t toByte(float value) noexcept {
    return static_cast<uint8_t>(clamp01(value) * 255.0f + 0.5f);
}

int64_t floorDiv(int64_t a, int64_t b) noexcept {
    const auto quotient = a / b;
    return (a % b != 0 && (a < 0) != (b < 0)) ? quotient - 1 : quotient;
}

int64_t ceilDiv(int64_t a, int64_t b) noexcept {
    const auto quotient = a / b;
    return (a % b != 0 && (a < 0) == (b < 0)) ? quotient + 1 : quotient;
}

std::optional<ClipRect> clipRect(Size size, const gfx::ScissorRect& scissor) noexcept {
    int64_t left = 0;
    int64_t top = 0;
    int64_t right = size.width;
    int64_t bottom = size.height;
    if (scissor.width != 0 && scissor.height != 0) {
        left = std::max<int64_t>(left, scissor.x);
        top = std::max<int64_t>(top, scissor.y);
        right = std::min<int64_t>(right, static_cast<int64_t>(scissor.x) + scissor.width);
        bottom = std::min<int64_t>(bottom, static_cast<int64_t>(scissor.y) + scissor.height);
    }
    if (left >= right || top >= bottom) {
        return std::nullopt;
    }
    return ClipRect{.left = static_cast<int32_t>(left),
                    .top = static_cast<int32_t>(top),
                    .right = static_cast<int32_t>(right),
                    .bottom = static_cast<int32_t>(bottom)};
}

std::optional<BlendKind> blendKind(const gfx::ColorMode& mode) noexcept {
    if (mode.blendFunction.is<gfx::ColorMode::Replace>()) {
        return BlendKind::Replace;
    }
    if (mode.blendFunction.is<gfx::ColorMode::Add>()) {
        const auto& add = mode.blendFunction.get<gfx::ColorMode::Add>();
        if (add.srcFactor == gfx::ColorBlendFactorType::One &&
            add.dstFactor == gfx::ColorBlendFactorType::OneMinusSrcAlpha) {
            return BlendKind::SourceOver;
        }
    }
    return std::nullopt;
}

bool depthPasses(gfx::DepthFunctionType func, float incoming, float stored) noexcept {
    switch (func) {
        case gfx::DepthFunctionType::Never:
            return false;
        case gfx::DepthFunctionType::Less:
            return incoming < stored;
        case gfx::DepthFunctionType::Equal:
            return incoming == stored;
        case gfx::DepthFunctionType::LessEqual:
            return incoming <= stored;
        case gfx::DepthFunctionType::Greater:
            return incoming > stored;
        case gfx::DepthFunctionType::NotEqual:
            return incoming != stored;
        case gfx::DepthFunctionType::GreaterEqual:
            return incoming >= stored;
        case gfx::DepthFunctionType::Always:
            return true;
    }
    return true;
}

bool stencilPasses(gfx::StencilFunctionType func, uint8_t ref, uint8_t value) noexcept {
    switch (func) {
        case gfx::StencilFunctionType::Never:
            return false;
        case gfx::StencilFunctionType::Less:
            return ref < value;
        case gfx::StencilFunctionType::Equal:
            return ref == value;
        case gfx::StencilFunctionType::LessEqual:
            return ref <= value;
        case gfx::StencilFunctionType::Greater:
            return ref > value;
        case gfx::StencilFunctionType::NotEqual:
            return ref != value;
        case gfx::StencilFunctionType::GreaterEqual:
            return ref >= value;
        case gfx::StencilFunctionType::Always:
            return true;
    }
    return true;
}

void applyStencilOp(const FragmentState& state, gfx::StencilOpType op, uint8_t& value) noexcept {
    if (state.stencilWriteMask == 0) {
        return;
    }
    uint8_t result = value;
    switch (op) {
        case gfx::StencilOpType::Keep:
            return;
        case gfx::StencilOpType::Zero:
            result = 0;
            break;
        case gfx::StencilOpType::Replace:
            result = state.stencilRef;
            break;
        case gfx::StencilOpType::Increment:
            result = value == 0xFF ? value : static_cast<uint8_t>(value + 1);
            break;
        case gfx::StencilOpType::Decrement:
            result = value == 0 ? value : static_cast<uint8_t>(value - 1);
            break;
        case gfx::StencilOpType::Invert:
            result = static_cast<uint8_t>(~value);
            break;
        case gfx::StencilOpType::IncrementWrap:
            result = static_cast<uint8_t>(value + 1);
            break;
        case gfx::StencilOpType::DecrementWrap:
            result = static_cast<uint8_t>(value - 1);
            break;
    }
    value = static_cast<uint8_t>((value & ~state.stencilWriteMask) | (result & state.stencilWriteMask));
}

FragmentState fragmentState(const Framebuffer& framebuffer, const DrawState& draw, BlendKind blend) noexcept {
    FragmentState state;
    state.blend = blend;
    state.colorMask = {draw.color.mask.r, draw.color.mask.g, draw.color.mask.b, draw.color.mask.a};
    state.writeColor = draw.color.mask.r || draw.color.mask.g || draw.color.mask.b || draw.color.mask.a;

    // Without an attachment its test passes and nothing is written, as in Direct3D 11.
    state.depthTest = framebuffer.depth != nullptr;
    state.depthWrite = draw.depth.mask == gfx::DepthMaskType::ReadWrite;
    state.depthFunc = draw.depth.func;
    state.depthMin = clamp01(std::min(draw.depth.range.min, draw.depth.range.max));
    state.depthMax = clamp01(std::max(draw.depth.range.min, draw.depth.range.max));

    StencilTestVisitor test;
    apply_visitor(test, draw.stencil.test);
    state.stencilTest = framebuffer.stencil != nullptr;
    state.stencilFunc = test.func;
    state.stencilReadMask = test.readMask;
    state.stencilRef = static_cast<uint8_t>(draw.stencil.ref);
    state.stencilWriteMask = static_cast<uint8_t>(draw.stencil.mask);
    state.stencilFail = draw.stencil.fail;
    state.stencilDepthFail = draw.stencil.depthFail;
    state.stencilPass = draw.stencil.pass;

    state.stencilFill = !state.writeColor && state.stencilTest &&
                        state.stencilFunc == gfx::StencilFunctionType::Always &&
                        state.stencilPass == gfx::StencilOpType::Replace && state.stencilWriteMask == 0xFF &&
                        (!state.depthTest || (state.depthFunc == gfx::DepthFunctionType::Always && !state.depthWrite));
    return state;
}

void shadeFragment(const DrawContext& context, std::size_t index, float depth, const float* varyings) {
    const auto& state = context.state;
    const auto& framebuffer = context.framebuffer;

    uint8_t* stencil = state.stencilTest ? framebuffer.stencil + index : nullptr;
    if (stencil && !stencilPasses(state.stencilFunc,
                                  state.stencilRef & state.stencilReadMask,
                                  *stencil & state.stencilReadMask)) {
        applyStencilOp(state, state.stencilFail, *stencil);
        return;
    }
    if (state.depthTest) {
        float& stored = framebuffer.depth[index];
        if (!depthPasses(state.depthFunc, depth, stored)) {
            if (stencil) {
                applyStencilOp(state, state.stencilDepthFail, *stencil);
            }
            return;
        }
        if (state.depthWrite) {
            stored = depth;
        }
    }
    if (stencil) {
        applyStencilOp(state, state.stencilPass, *stencil);
    }
    if (!state.writeColor) {
        return;
    }

    const auto source = context.program.fragment(context.inputs, context.constants, varyings);
    uint8_t* pixel = framebuffer.color + index * 4;
    if (state.blend == BlendKind::SourceOver) {
        const float alpha = clamp01(source[3]);
        const float keep = (1.0f - alpha) / 255.0f;
        for (std::size_t i = 0; i < 4; ++i) {
            if (state.colorMask[i]) {
                pixel[i] = toByte(clamp01(source[i]) + pixel[i] * keep);
            }
        }
    } else {
        for (std::size_t i = 0; i < 4; ++i) {
            if (state.colorMask[i]) {
                pixel[i] = toByte(source[i]);
            }
        }
    }
}

bool cullTriangle(const gfx::CullFaceMode& cull, bool clockwise) noexcept {
    if (!cull.enabled) {
        return false;
    }
    const bool front = (cull.winding == gfx::CullFaceWindingType::Clockwise) == clockwise;
    switch (cull.side) {
        case gfx::CullFaceSideType::Front:
            return front;
        case gfx::CullFaceSideType::Back:
            return !front;
        case gfx::CullFaceSideType::FrontAndBack:
            return true;
    }
    return false;
}

struct Edge {
    int64_t dx = 0;
    int64_t dy = 0;
    int64_t ax = 0;
    int64_t ay = 0;
    int64_t bias = 0;

    // Positive on the inner side of an edge of a triangle with a positive area.
    int64_t at(int64_t px, int64_t py) const noexcept { return dx * (py - ay) - dy * (px - ax); }
};

Edge makeEdge(int64_t ax, int64_t ay, int64_t bx, int64_t by) noexcept {
    Edge edge{.dx = bx - ax, .dy = by - ay, .ax = ax, .ay = ay, .bias = 0};
    // Top-left rule: a pixel center on a top or left edge belongs to the triangle, on other edges to its neighbor.
    const bool topLeft = edge.dy < 0 || (edge.dy == 0 && edge.dx > 0);
    edge.bias = topLeft ? 0 : -1;
    return edge;
}

void drawTriangle(const DrawContext& context,
                  const gfx::CullFaceMode& cull,
                  const ShadedVertex* v0,
                  const ShadedVertex* v1,
                  const ShadedVertex* v2) {
    int64_t x0 = std::llround(v0->x * subpixelScale);
    int64_t y0 = std::llround(v0->y * subpixelScale);
    int64_t x1 = std::llround(v1->x * subpixelScale);
    int64_t y1 = std::llround(v1->y * subpixelScale);
    int64_t x2 = std::llround(v2->x * subpixelScale);
    int64_t y2 = std::llround(v2->y * subpixelScale);

    auto area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
    if (area == 0) {
        return;
    }
    // Rows grow downwards, so a positive area is clockwise on the target, where Direct3D 11 defines the winding.
    if (cullTriangle(cull, area > 0)) {
        return;
    }
    if (area < 0) {
        std::swap(v1, v2);
        std::swap(x1, x2);
        std::swap(y1, y2);
        area = -area;
    }

    const auto& clip = context.clip;
    const auto minX = std::max<int64_t>(clip.left, ceilDiv(std::min({x0, x1, x2}) - subpixelHalf, subpixelScale));
    const auto maxX = std::min<int64_t>(clip.right - 1, floorDiv(std::max({x0, x1, x2}) - subpixelHalf, subpixelScale));
    const auto minY = std::max<int64_t>(clip.top, ceilDiv(std::min({y0, y1, y2}) - subpixelHalf, subpixelScale));
    const auto maxY = std::min<int64_t>(clip.bottom - 1,
                                        floorDiv(std::max({y0, y1, y2}) - subpixelHalf, subpixelScale));
    if (minX > maxX || minY > maxY) {
        return;
    }

    // Each edge function is the barycentric weight of the opposite vertex, scaled by the area.
    const std::array<Edge, 3> edges{makeEdge(x1, y1, x2, y2), makeEdge(x2, y2, x0, y0), makeEdge(x0, y0, x1, y1)};
    std::array<int64_t, 3> steps;
    for (std::size_t k = 0; k < 3; ++k) {
        steps[k] = -edges[k].dy * subpixelScale;
    }

    const auto count = context.varyings;
    std::array<float, maxVaryings> base{};
    std::array<float, maxVaryings> delta1{};
    std::array<float, maxVaryings> delta2{};
    for (uint32_t k = 0; k < count; ++k) {
        base[k] = v0->out.varyings[k];
        delta1[k] = v1->out.varyings[k] - base[k];
        delta2[k] = v2->out.varyings[k] - base[k];
    }
    const float baseW = v0->invW;
    const float deltaW1 = v1->invW - baseW;
    const float deltaW2 = v2->invW - baseW;
    const float baseZ = v0->depth;
    const float deltaZ1 = v1->depth - baseZ;
    const float deltaZ2 = v2->depth - baseZ;
    const double invArea = 1.0 / static_cast<double>(area);
    const float depthMin = context.state.depthMin;
    const float depthMax = context.state.depthMax;

    const auto width = static_cast<std::size_t>(context.framebuffer.size.width);
    const auto startX = minX * subpixelScale + subpixelHalf;
    std::array<float, maxVaryings> varyings{};
    for (auto y = minY; y <= maxY; ++y) {
        const auto centerY = y * subpixelScale + subpixelHalf;

        // The exact span of pixel centers inside all three edges, with the fill rule's bias.
        auto first = minX;
        auto last = maxX;
        std::array<int64_t, 3> values;
        bool empty = false;
        for (std::size_t k = 0; k < 3; ++k) {
            values[k] = edges[k].at(startX, centerY);
            const auto value = values[k] + edges[k].bias;
            if (steps[k] > 0) {
                first = std::max(first, minX + ceilDiv(-value, steps[k]));
            } else if (steps[k] < 0) {
                last = std::min(last, minX + floorDiv(value, -steps[k]));
            } else if (value < 0) {
                empty = true;
            }
        }
        if (empty || first > last) {
            continue;
        }
        if (context.state.stencilFill) {
            const auto row = static_cast<std::size_t>(y) * width;
            std::memset(context.framebuffer.stencil + row + static_cast<std::size_t>(first),
                        context.state.stencilRef,
                        static_cast<std::size_t>(last - first + 1));
            continue;
        }

        auto weight1 = values[1] + steps[1] * (first - minX);
        auto weight2 = values[2] + steps[2] * (first - minX);
        auto index = static_cast<std::size_t>(y) * width + static_cast<std::size_t>(first);
        for (auto x = first; x <= last; ++x, ++index, weight1 += steps[1], weight2 += steps[2]) {
            const auto l1 = static_cast<float>(static_cast<double>(weight1) * invArea);
            const auto l2 = static_cast<float>(static_cast<double>(weight2) * invArea);
            const float w = 1.0f / (baseW + l1 * deltaW1 + l2 * deltaW2);
            for (uint32_t k = 0; k < count; ++k) {
                varyings[k] = (base[k] + l1 * delta1[k] + l2 * delta2[k]) * w;
            }
            const float depth = baseZ + l1 * deltaZ1 + l2 * deltaZ2;
            shadeFragment(context,
                          index,
                          depth > depthMin ? (depth < depthMax ? depth : depthMax) : depthMin,
                          varyings.data());
        }
    }
}

void drawLine(const DrawContext& context, const ShadedVertex* a, const ShadedVertex* b) {
    const double dx = b->x - a->x;
    const double dy = b->y - a->y;
    if (dx == 0.0 && dy == 0.0) {
        return;
    }

    // Liang-Barsky: the parameter range of the segment inside the clip rectangle.
    const auto& clip = context.clip;
    double t0 = 0.0;
    double t1 = 1.0;
    const auto keep = [&](double p, double q) {
        if (p == 0.0) {
            return q >= 0.0;
        }
        const double r = q / p;
        if (p < 0.0) {
            if (r > t1) {
                return false;
            }
            t0 = std::max(t0, r);
        } else {
            if (r < t0) {
                return false;
            }
            t1 = std::min(t1, r);
        }
        return true;
    };
    if (!keep(-dx, a->x - clip.left) || !keep(dx, clip.right - a->x) || !keep(-dy, a->y - clip.top) ||
        !keep(dy, clip.bottom - a->y) || !(t0 < t1)) {
        return;
    }

    const bool xMajor = std::abs(dx) >= std::abs(dy);
    const double major0 = xMajor ? a->x : a->y;
    const double majorDelta = xMajor ? dx : dy;
    const double minor0 = xMajor ? a->y : a->x;
    const double minorDelta = xMajor ? dy : dx;
    const double majorLow = xMajor ? clip.left : clip.top;
    const double majorHigh = xMajor ? clip.right : clip.bottom;
    const double minorLow = xMajor ? clip.top : clip.left;
    const double minorHigh = xMajor ? clip.bottom : clip.right;

    const auto count = context.varyings;
    const float depthMin = context.state.depthMin;
    const float depthMax = context.state.depthMax;
    const auto width = static_cast<std::size_t>(context.framebuffer.size.width);
    std::array<float, maxVaryings> varyings{};
    const auto emit = [&](int64_t x, int64_t y, double t) {
        const auto f = static_cast<float>(t);
        const float w = 1.0f / (a->invW + f * (b->invW - a->invW));
        for (uint32_t k = 0; k < count; ++k) {
            varyings[k] = (a->out.varyings[k] + f * (b->out.varyings[k] - a->out.varyings[k])) * w;
        }
        const float depth = a->depth + f * (b->depth - a->depth);
        shadeFragment(context,
                      static_cast<std::size_t>(y) * width + static_cast<std::size_t>(x),
                      depth > depthMin ? (depth < depthMax ? depth : depthMax) : depthMin,
                      varyings.data());
    };

    // The pixel holding the start point is drawn and the one holding the end point is not: shared endpoints draw once.
    const auto startX = static_cast<int64_t>(std::floor(a->x));
    const auto startY = static_cast<int64_t>(std::floor(a->y));
    const auto endX = static_cast<int64_t>(std::floor(b->x));
    const auto endY = static_cast<int64_t>(std::floor(b->y));
    if (startX == endX && startY == endY) {
        return;
    }
    if (startX >= clip.left && startX < clip.right && startY >= clip.top && startY < clip.bottom) {
        emit(startX, startY, 0.0);
    }

    // One pixel per major axis center inside the clipped segment.
    const double start = major0 + t0 * majorDelta;
    const double end = major0 + t1 * majorDelta;
    const double first = std::max(std::ceil(std::min(start, end) - 0.5), majorLow);
    const double last = std::min(std::floor(std::max(start, end) - 0.5), majorHigh - 1.0);
    if (!(first <= last)) {
        return;
    }
    for (auto i = static_cast<int64_t>(first); i <= static_cast<int64_t>(last); ++i) {
        const double t = (static_cast<double>(i) + 0.5 - major0) / majorDelta;
        const double minor = minor0 + t * minorDelta;
        if (!(minor >= minorLow && minor < minorHigh)) {
            continue;
        }
        const auto j = static_cast<int64_t>(std::floor(minor));
        const auto x = xMajor ? i : j;
        const auto y = xMajor ? j : i;
        if ((x == startX && y == startY) || (x == endX && y == endY)) {
            continue;
        }
        emit(x, y, t);
    }
}

template <typename T>
std::array<float, 4> readComponents(const uint8_t* element, std::size_t elementSize) noexcept {
    std::array<float, 4> result{};
    const auto components = std::min(elementSize / sizeof(T), result.size());
    for (std::size_t i = 0; i < components; ++i) {
        T value;
        std::memcpy(&value, element + i * sizeof(T), sizeof(T));
        result[i] = static_cast<float>(value);
    }
    return result;
}

} // namespace

std::array<float, 4> ShaderInputs::attribute(std::size_t index, std::size_t vertex) const noexcept {
    std::array<float, 4> result{};
    if (index >= attributes.size()) {
        return result;
    }
    const auto& stream = attributes[index];
    const auto elementSize = stream.elementSize;
    if (!stream.bound || !stream.data || elementSize == 0 || stream.size < elementSize) {
        return result;
    }
    if (stream.vertexOffset > std::numeric_limits<std::size_t>::max() - vertex) {
        return result;
    }
    vertex += stream.vertexOffset;
    // The element must end inside the buffer; dividing instead of multiplying cannot overflow.
    const auto lastStart = stream.size - elementSize;
    if (stream.offset > lastStart || (stream.stride != 0 && vertex > (lastStart - stream.offset) / stream.stride)) {
        return result;
    }
    const auto* element = stream.data + stream.offset + (stream.stride != 0 ? vertex * stream.stride : 0);

    // Each type reads as many components of its scalar as fill the whole element, at most the first four.
    switch (stream.type) {
        case gfx::AttributeDataType::Byte:
        case gfx::AttributeDataType::Byte2:
        case gfx::AttributeDataType::Byte3:
        case gfx::AttributeDataType::Byte4:
            return readComponents<int8_t>(element, elementSize);
        case gfx::AttributeDataType::UByte:
        case gfx::AttributeDataType::UByte2:
        case gfx::AttributeDataType::UByte3:
        case gfx::AttributeDataType::UByte4:
            return readComponents<uint8_t>(element, elementSize);
        case gfx::AttributeDataType::Short:
        case gfx::AttributeDataType::Short2:
        case gfx::AttributeDataType::Short3:
        case gfx::AttributeDataType::Short4:
            return readComponents<int16_t>(element, elementSize);
        case gfx::AttributeDataType::UShort:
        case gfx::AttributeDataType::UShort2:
        case gfx::AttributeDataType::UShort3:
        case gfx::AttributeDataType::UShort4:
        case gfx::AttributeDataType::UShort8:
            return readComponents<uint16_t>(element, elementSize);
        case gfx::AttributeDataType::Int:
        case gfx::AttributeDataType::Int2:
        case gfx::AttributeDataType::Int3:
        case gfx::AttributeDataType::Int4:
            return readComponents<int32_t>(element, elementSize);
        case gfx::AttributeDataType::UInt:
        case gfx::AttributeDataType::UInt2:
        case gfx::AttributeDataType::UInt3:
        case gfx::AttributeDataType::UInt4:
            return readComponents<uint32_t>(element, elementSize);
        case gfx::AttributeDataType::Float:
        case gfx::AttributeDataType::Float2:
        case gfx::AttributeDataType::Float3:
        case gfx::AttributeDataType::Float4:
            return readComponents<float>(element, elementSize);
        case gfx::AttributeDataType::UByte4Normalized:
            result = readComponents<uint8_t>(element, elementSize);
            for (auto& value : result) {
                value /= 255.0f;
            }
            return result;
        case gfx::AttributeDataType::Invalid:
            break;
    }
    return result;
}

void Rasterizer::clear(const Framebuffer& framebuffer,
                       const std::optional<Color>& color,
                       const std::optional<float>& depth,
                       const std::optional<int32_t>& stencil) noexcept {
    const auto pixels = checkedByteCount(framebuffer.size, 1);
    if (pixels == 0) {
        return;
    }
    if (color && framebuffer.color) {
        const std::array<uint8_t, 4> value{toByte(color->r), toByte(color->g), toByte(color->b), toByte(color->a)};
        auto* pixel = framebuffer.color;
        for (std::size_t i = 0; i < pixels; ++i, pixel += 4) {
            std::memcpy(pixel, value.data(), value.size());
        }
    }
    if (depth && framebuffer.depth) {
        std::fill_n(framebuffer.depth, pixels, clamp01(*depth));
    }
    if (stencil && framebuffer.stencil) {
        std::memset(framebuffer.stencil, static_cast<uint8_t>(*stencil), pixels);
    }
}

void Rasterizer::draw(const Framebuffer& framebuffer,
                      const DrawState& state,
                      const Program& program,
                      const ShaderInputs& inputs,
                      const DrawCall& call) {
    const bool triangles = call.mode == gfx::DrawModeType::Triangles;
    if (!triangles && call.mode != gfx::DrawModeType::Lines) {
        return;
    }
    if (!framebuffer.color || checkedByteCount(framebuffer.size, 4) == 0 || !program.vertex) {
        return;
    }
    if (!call.indices || call.indexOffset > call.indexCount || call.indexLength > call.indexCount - call.indexOffset) {
        return;
    }
    const auto clip = clipRect(framebuffer.size, state.scissor);
    const auto blend = blendKind(state.color);
    if (!clip || !blend) {
        return;
    }
    const auto fragment = fragmentState(framebuffer, state, *blend);
    if (fragment.writeColor && !program.fragment) {
        return;
    }

    const std::size_t verticesPerPrimitive = triangles ? 3 : 2;
    const auto indexLength = call.indexLength - call.indexLength % verticesPerPrimitive;
    if (indexLength == 0) {
        return;
    }
    const auto* indices = call.indices + call.indexOffset;

    // Shade every vertex of the index range the segment references once.
    const auto [lowest, highest] = std::minmax_element(indices, indices + indexLength);
    const std::size_t firstIndex = *lowest;
    const std::size_t indexRange = static_cast<std::size_t>(*highest) - firstIndex + 1;
    vertices.resize(indexRange);

    alignas(constantsAlignment) unsigned char storage[maxConstantsSize];
    const void* constants = program.prepare ? program.prepare(inputs, storage) : nullptr;
    const auto varyings = std::min<uint32_t>(program.varyings, static_cast<uint32_t>(maxVaryings));
    const auto width = static_cast<double>(framebuffer.size.width);
    const auto height = static_cast<double>(framebuffer.size.height);
    const double depthMin = state.depth.range.min;
    const double depthSpan = static_cast<double>(state.depth.range.max) - state.depth.range.min;
    for (std::size_t i = 0; i < indexRange; ++i) {
        auto& vertex = vertices[i];
        vertex.valid = false;
        const auto index = firstIndex + i;
        if (call.baseVertex >= call.vertexCount || index >= call.vertexCount - call.baseVertex) {
            continue;
        }
        vertex.out = VertexOut{};
        program.vertex(inputs, constants, call.baseVertex + index, vertex.out);

        const auto& position = vertex.out.position;
        if (!std::isfinite(position[0]) || !std::isfinite(position[1]) || !std::isfinite(position[2]) ||
            !(position[3] > minW) || !std::isfinite(position[3])) {
            continue;
        }
        const double invW = 1.0 / position[3];
        vertex.x = (position[0] * invW * 0.5 + 0.5) * width;
        vertex.y = (0.5 - position[1] * invW * 0.5) * height;
        if (!(std::abs(vertex.x) <= guardBand && std::abs(vertex.y) <= guardBand)) {
            continue;
        }
        const double z = position[2] * invW;
        vertex.depth = static_cast<float>(depthMin + depthSpan * (z > 0.0 ? (z < 1.0 ? z : 1.0) : 0.0));
        vertex.invW = static_cast<float>(invW);
        for (uint32_t k = 0; k < varyings; ++k) {
            vertex.out.varyings[k] *= vertex.invW;
        }
        vertex.valid = true;
    }

    const DrawContext context{
        .framebuffer = framebuffer,
        .state = fragment,
        .clip = *clip,
        .program = program,
        .inputs = inputs,
        .constants = constants,
        .varyings = varyings,
    };
    for (std::size_t i = 0; i < indexLength; i += verticesPerPrimitive) {
        const auto* a = &vertices[indices[i] - firstIndex];
        const auto* b = &vertices[indices[i + 1] - firstIndex];
        if (!a->valid || !b->valid) {
            continue;
        }
        if (triangles) {
            const auto* c = &vertices[indices[i + 2] - firstIndex];
            if (c->valid) {
                drawTriangle(context, state.cull, a, b, c);
            }
        } else {
            drawLine(context, a, b);
        }
    }
}

} // namespace software
} // namespace mln
