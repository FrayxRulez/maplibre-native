#pragma once

#include <mln/qrhi/buffer_resource.hpp>
#include <mln/shaders/shader_defines.hpp>
#include <mln/shaders/shader_program_base.hpp>
#include <mln/software/vertex_attribute.hpp>

#include <rhi/qrhi.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace mln {
namespace shaders {
struct AttributeInfo;
struct TextureInfo;
} // namespace shaders

namespace qrhi {

class Context;

/// Draw UBOs bind at their engine ids, then the variant block and the samplers, as `common.glsl` repeats.
constexpr uint32_t variantUBOBinding = shaders::maxUBOCountPerShader;
constexpr uint32_t firstSamplerBinding = variantUBOBinding + 1;
constexpr uint32_t bindingCount = firstSamplerBinding + shaders::maxTextureCountPerShader;
static_assert(variantUBOBinding == 5 && firstSamplerBinding == 6);
static_assert(shaders::maxAttributeCountPerShader <= 32);

/// Absent and uniform-fed inputs read one zero vertex of this size, bound per instance and drawn as one instance.
constexpr std::size_t zeroVertexSize = 16;

/// The input format of engine vertex data; 16-bit pairs arrive as 32-bit words that `common.glsl` unpacks.
std::optional<QRhiVertexInputAttribute::Format> vertexInputFormat(gfx::AttributeDataType);

struct UniformBlockInfo {
    uint32_t binding;
    std::size_t size;
};

struct VertexInput {
    int location;
    QRhiVertexInputAttribute::Format format;
};

struct ProgramStages {
    QShader vertex;
    QShader fragment;
    std::array<QRhiShaderResourceBinding::StageFlags, bindingCount> bindingStages{};
    std::vector<VertexInput> inputs;
};

std::shared_ptr<const ProgramStages> loadProgramStages(Context&,
                                                       const char* stem,
                                                       std::span<const UniformBlockInfo> blocks,
                                                       std::size_t textureCount);

/// The variant block holds a bit per attribute location fed from the evaluated UBO and the clip-space correction.
class ShaderProgram final : public gfx::ShaderProgramBase {
public:
    ShaderProgram(Context&, std::string name, std::shared_ptr<const ProgramStages>, uint32_t uniformMask);
    ~ShaderProgram() noexcept override;

    static constexpr std::string_view Name{"GenericQRhiShader"};
    const std::string_view typeName() const noexcept override { return Name; }

    const std::string& getName() const { return shaderName; }
    const ProgramStages& getStages() const { return *stages; }
    QRhiBuffer* getVariantBuffer() const { return variant.get(); }

    std::optional<size_t> getSamplerLocation(const size_t id) const override;

    const gfx::VertexAttributeArray& getVertexAttributes() const override { return vertexAttributes; }
    const gfx::VertexAttributeArray& getInstanceAttributes() const override { return instanceAttributes; }

    void initVertexAttribute(const shaders::AttributeInfo&);
    void initTexture(const shaders::TextureInfo&);

private:
    std::string shaderName;
    std::shared_ptr<const ProgramStages> stages;
    BufferResource variant;

    software::VertexAttributeArray vertexAttributes;
    software::VertexAttributeArray instanceAttributes;
    std::array<std::optional<size_t>, shaders::maxTextureCountPerShader> textureBindings;
};

} // namespace qrhi
} // namespace mln
