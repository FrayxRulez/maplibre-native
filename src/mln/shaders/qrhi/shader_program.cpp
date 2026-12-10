#include <mln/shaders/qrhi/shader_program.hpp>

#include <mln/qrhi/context.hpp>
#include <mln/qrhi/renderer_backend.hpp>
#include <mln/shaders/software/shader_program.hpp>

#include <QtCore/QFile>

#include <algorithm>
#include <cassert>

namespace mln {
namespace qrhi {

namespace {

struct alignas(16) VariantUBO {
    uint32_t uniform_mask;
    float clip_y;
    float clip_z;
    float clip_w;
};
static_assert(sizeof(VariantUBO) == 16);

QShader loadShader(const char* stem, const char* extension, QShader::Stage stage) {
    QFile file(QString::fromLatin1(":/shaders/maplibre/%1.%2.qsb").arg(QLatin1String(stem), QLatin1String(extension)));
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    auto shader = QShader::fromSerialized(file.readAll());
    return (shader.isValid() && shader.stage() == stage) ? shader : QShader();
}

std::optional<QRhiVertexInputAttribute::Format> declaredFormat(QShaderDescription::VariableType type) {
    switch (type) {
        case QShaderDescription::Float:
            return QRhiVertexInputAttribute::Float;
        case QShaderDescription::Vec2:
            return QRhiVertexInputAttribute::Float2;
        case QShaderDescription::Vec3:
            return QRhiVertexInputAttribute::Float3;
        case QShaderDescription::Vec4:
            return QRhiVertexInputAttribute::Float4;
        case QShaderDescription::Uint:
            return QRhiVertexInputAttribute::UInt;
        case QShaderDescription::Uint2:
            return QRhiVertexInputAttribute::UInt2;
        default:
            return std::nullopt;
    }
}

const char* collect(ProgramStages& stages,
                    QRhiShaderResourceBinding::StageFlag stage,
                    const QShaderDescription& description,
                    std::span<const UniformBlockInfo> blocks,
                    std::size_t textureCount) {
    for (const auto& block : description.uniformBlocks()) {
        const auto binding = static_cast<uint32_t>(block.binding);
        const auto known = std::find_if(
            blocks.begin(), blocks.end(), [&](const UniformBlockInfo& info) { return info.binding == binding; });
        const auto limit = (binding == variantUBOBinding) ? sizeof(VariantUBO)
                           : (known != blocks.end())      ? known->size
                                                          : 0;
        if (block.size <= 0 || static_cast<std::size_t>(block.size) > limit) {
            return "a uniform block doesn't match the engine's buffer";
        }
        stages.bindingStages[binding] |= stage;
    }
    for (const auto& sampler : description.combinedImageSamplers()) {
        const auto slot = sampler.binding - static_cast<int>(firstSamplerBinding);
        if (slot < 0 || static_cast<std::size_t>(slot) >= textureCount) {
            return "a sampler has no texture slot";
        }
        stages.bindingStages[sampler.binding] |= stage;
    }
    return nullptr;
}

// GLSL 150 links stage inputs and the uniforms that replace blocks by name.
const char* matchInterfaces(const QShaderDescription& vertex, const QShaderDescription& fragment) {
    const auto outputs = vertex.outputVariables();
    for (const auto& input : fragment.inputVariables()) {
        if (std::find(outputs.begin(), outputs.end(), input) == outputs.end()) {
            return "a fragment input doesn't match a vertex output";
        }
    }
    const auto vertexBlocks = vertex.uniformBlocks();
    for (const auto& block : fragment.uniformBlocks()) {
        for (const auto& other : vertexBlocks) {
            if (other.structName == block.structName && !(other == block)) {
                return "the stages declare a uniform block differently";
            }
        }
    }
    return nullptr;
}

const char* load(ProgramStages& stages,
                 const char* stem,
                 std::span<const UniformBlockInfo> blocks,
                 std::size_t textureCount) {
    stages.vertex = loadShader(stem, "vert", QShader::VertexStage);
    stages.fragment = loadShader(stem, "frag", QShader::FragmentStage);
    if (!stages.vertex.isValid() || !stages.fragment.isValid()) {
        return "a stage is missing";
    }
    const auto vertex = stages.vertex.description();
    const auto fragment = stages.fragment.description();
    if (const auto failure = collect(stages, QRhiShaderResourceBinding::VertexStage, vertex, blocks, textureCount)) {
        return failure;
    }
    if (const auto failure = collect(stages, QRhiShaderResourceBinding::FragmentStage, fragment, blocks, textureCount)) {
        return failure;
    }
    if (const auto failure = matchInterfaces(vertex, fragment)) {
        return failure;
    }
    for (const auto& input : vertex.inputVariables()) {
        const auto format = declaredFormat(input.type);
        if (!format || input.location < 0 || input.location >= static_cast<int>(shaders::maxAttributeCountPerShader)) {
            return "a vertex input has no attribute";
        }
        stages.inputs.push_back({input.location, *format});
    }
    return nullptr;
}

} // namespace

std::optional<QRhiVertexInputAttribute::Format> vertexInputFormat(gfx::AttributeDataType type) {
    switch (type) {
        case gfx::AttributeDataType::Short2:
            return QRhiVertexInputAttribute::UInt;
        case gfx::AttributeDataType::Short4:
        case gfx::AttributeDataType::UShort4:
            return QRhiVertexInputAttribute::UInt2;
        case gfx::AttributeDataType::UByte4:
            return QRhiVertexInputAttribute::UNormByte4;
        case gfx::AttributeDataType::Float:
            return QRhiVertexInputAttribute::Float;
        case gfx::AttributeDataType::Float2:
            return QRhiVertexInputAttribute::Float2;
        case gfx::AttributeDataType::Float3:
            return QRhiVertexInputAttribute::Float3;
        case gfx::AttributeDataType::Float4:
            return QRhiVertexInputAttribute::Float4;
        default:
            return std::nullopt;
    }
}

std::shared_ptr<const ProgramStages> loadProgramStages(Context& context,
                                                       const char* stem,
                                                       std::span<const UniformBlockInfo> blocks,
                                                       std::size_t textureCount) {
    auto stages = std::make_shared<ProgramStages>();
    if (const auto failure = load(*stages, stem, blocks, textureCount)) {
        context.getBackend().fail(std::string("the ") + stem + " program can't be used: " + failure);
        return nullptr;
    }
    return stages;
}

ShaderProgram::ShaderProgram(Context& context,
                             std::string name,
                             std::shared_ptr<const ProgramStages> stages_,
                             uint32_t uniformMask)
    : ShaderProgramBase(),
      shaderName(std::move(name)),
      stages(std::move(stages_)) {
    // QRhi::clipSpaceCorrMatrix() coefficients; Qt fills that static matrix on first use without synchronization.
    const auto& rhi = context.getBackend().getRhi();
    const auto depthZeroToOne = rhi.isClipDepthZeroToOne();
    const VariantUBO block{uniformMask,
                           rhi.isYUpInNDC() ? 1.0f : -1.0f,
                           depthZeroToOne ? 0.5f : 1.0f,
                           depthZeroToOne ? 0.5f : 0.0f};
    variant = context.createBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, &block, sizeof(block));
}

ShaderProgram::~ShaderProgram() noexcept = default;

std::optional<size_t> ShaderProgram::getSamplerLocation(const size_t id) const {
    return (id < textureBindings.size()) ? textureBindings[id] : std::nullopt;
}

void ShaderProgram::initVertexAttribute(const shaders::AttributeInfo& info) {
    assert(info.index < shaders::maxAttributeCountPerShader);
    const auto index = static_cast<int>(info.index);
#if !defined(NDEBUG)
    vertexAttributes.visitAttributes([&](const gfx::VertexAttribute& attrib) { assert(attrib.getIndex() != index); });
#endif
    vertexAttributes.set(info.id, index, info.dataType, 1);
}

void ShaderProgram::initTexture(const shaders::TextureInfo& info) {
    assert(info.id < textureBindings.size() && info.index < shaders::maxTextureCountPerShader);
    if (info.id < textureBindings.size() && info.index < shaders::maxTextureCountPerShader) {
        textureBindings[info.id] = firstSamplerBinding + info.index;
    }
}

} // namespace qrhi
} // namespace mln
