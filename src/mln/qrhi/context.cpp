#include <mln/qrhi/context.hpp>

#include <mln/qrhi/command_encoder.hpp>
#include <mln/qrhi/drawable_builder.hpp>
#include <mln/qrhi/layer_group.hpp>
#include <mln/qrhi/offscreen_texture.hpp>
#include <mln/qrhi/render_pass.hpp>
#include <mln/qrhi/renderer_backend.hpp>
#include <mln/qrhi/texture2d.hpp>
#include <mln/qrhi/upload_pass.hpp>
#include <mln/software/dynamic_texture.hpp>
#include <mln/software/vertex_attribute.hpp>
#include <mln/gfx/color_mode.hpp>
#include <mln/gfx/cull_face_mode.hpp>
#include <mln/gfx/depth_mode.hpp>
#include <mln/gfx/shader_group.hpp>
#include <mln/gfx/shader_registry.hpp>
#include <mln/gfx/stencil_mode.hpp>
#include <mln/renderer/render_static_data.hpp>
#include <mln/renderer/render_target.hpp>
#include <mln/shaders/qrhi/shader_group.hpp>
#include <mln/shaders/qrhi/shader_source.hpp>
#include <mln/shaders/shader_defines.hpp>
#include <mln/shaders/shader_program_base.hpp>
#include <mln/util/constants.hpp>
#include <mln/util/convert.hpp>
#include <mln/util/hash.hpp>

#include <cassert>
#include <cstring>

namespace mln {
namespace qrhi {

namespace {

constexpr quint32 clipMatrixSize = sizeof(float) * 16;

using Pipeline = QRhiGraphicsPipeline;

Pipeline::Topology topology(gfx::DrawModeType mode) {
    switch (mode) {
        case gfx::DrawModeType::Points:
            return Pipeline::Points;
        case gfx::DrawModeType::Lines:
            return Pipeline::Lines;
        case gfx::DrawModeType::LineStrip:
            return Pipeline::LineStrip;
        case gfx::DrawModeType::TriangleStrip:
            return Pipeline::TriangleStrip;
        case gfx::DrawModeType::TriangleFan:
            return Pipeline::TriangleFan;
        default:
            return Pipeline::Triangles;
    }
}

// Alpha factors take the alpha counterpart of a color factor, as in the D3D11 backend.
Pipeline::BlendFactor blendFactor(gfx::ColorBlendFactorType factor, bool alpha) {
    switch (factor) {
        case gfx::ColorBlendFactorType::Zero:
            return Pipeline::Zero;
        case gfx::ColorBlendFactorType::One:
            return Pipeline::One;
        case gfx::ColorBlendFactorType::SrcColor:
            return alpha ? Pipeline::SrcAlpha : Pipeline::SrcColor;
        case gfx::ColorBlendFactorType::OneMinusSrcColor:
            return alpha ? Pipeline::OneMinusSrcAlpha : Pipeline::OneMinusSrcColor;
        case gfx::ColorBlendFactorType::SrcAlpha:
            return Pipeline::SrcAlpha;
        case gfx::ColorBlendFactorType::OneMinusSrcAlpha:
            return Pipeline::OneMinusSrcAlpha;
        case gfx::ColorBlendFactorType::DstAlpha:
            return Pipeline::DstAlpha;
        case gfx::ColorBlendFactorType::OneMinusDstAlpha:
            return Pipeline::OneMinusDstAlpha;
        case gfx::ColorBlendFactorType::DstColor:
            return alpha ? Pipeline::DstAlpha : Pipeline::DstColor;
        case gfx::ColorBlendFactorType::OneMinusDstColor:
            return alpha ? Pipeline::OneMinusDstAlpha : Pipeline::OneMinusDstColor;
        case gfx::ColorBlendFactorType::SrcAlphaSaturate:
            return Pipeline::SrcAlphaSaturate;
        case gfx::ColorBlendFactorType::ConstantColor:
            return alpha ? Pipeline::ConstantAlpha : Pipeline::ConstantColor;
        case gfx::ColorBlendFactorType::OneMinusConstantColor:
            return alpha ? Pipeline::OneMinusConstantAlpha : Pipeline::OneMinusConstantColor;
        case gfx::ColorBlendFactorType::ConstantAlpha:
            return Pipeline::ConstantAlpha;
        case gfx::ColorBlendFactorType::OneMinusConstantAlpha:
            return Pipeline::OneMinusConstantAlpha;
    }
    return Pipeline::One;
}

Pipeline::BlendOp blendOperation(gfx::ColorBlendEquationType equation) {
    switch (equation) {
        case gfx::ColorBlendEquationType::Add:
            return Pipeline::Add;
        case gfx::ColorBlendEquationType::Subtract:
            return Pipeline::Subtract;
        case gfx::ColorBlendEquationType::ReverseSubtract:
            return Pipeline::ReverseSubtract;
    }
    return Pipeline::Add;
}

Pipeline::CompareOp comparison(gfx::DepthFunctionType func) {
    switch (func) {
        case gfx::DepthFunctionType::Never:
            return Pipeline::Never;
        case gfx::DepthFunctionType::Less:
            return Pipeline::Less;
        case gfx::DepthFunctionType::Equal:
            return Pipeline::Equal;
        case gfx::DepthFunctionType::LessEqual:
            return Pipeline::LessOrEqual;
        case gfx::DepthFunctionType::Greater:
            return Pipeline::Greater;
        case gfx::DepthFunctionType::NotEqual:
            return Pipeline::NotEqual;
        case gfx::DepthFunctionType::GreaterEqual:
            return Pipeline::GreaterOrEqual;
        case gfx::DepthFunctionType::Always:
            return Pipeline::Always;
    }
    return Pipeline::Always;
}

Pipeline::CompareOp comparison(gfx::StencilFunctionType func) {
    switch (func) {
        case gfx::StencilFunctionType::Never:
            return Pipeline::Never;
        case gfx::StencilFunctionType::Less:
            return Pipeline::Less;
        case gfx::StencilFunctionType::Equal:
            return Pipeline::Equal;
        case gfx::StencilFunctionType::LessEqual:
            return Pipeline::LessOrEqual;
        case gfx::StencilFunctionType::Greater:
            return Pipeline::Greater;
        case gfx::StencilFunctionType::NotEqual:
            return Pipeline::NotEqual;
        case gfx::StencilFunctionType::GreaterEqual:
            return Pipeline::GreaterOrEqual;
        case gfx::StencilFunctionType::Always:
            return Pipeline::Always;
    }
    return Pipeline::Always;
}

Pipeline::StencilOp stencilOperation(gfx::StencilOpType op) {
    switch (op) {
        case gfx::StencilOpType::Zero:
            return Pipeline::StencilZero;
        case gfx::StencilOpType::Keep:
            return Pipeline::Keep;
        case gfx::StencilOpType::Replace:
            return Pipeline::Replace;
        case gfx::StencilOpType::Increment:
            return Pipeline::IncrementAndClamp;
        case gfx::StencilOpType::Decrement:
            return Pipeline::DecrementAndClamp;
        case gfx::StencilOpType::Invert:
            return Pipeline::Invert;
        case gfx::StencilOpType::IncrementWrap:
            return Pipeline::IncrementAndWrap;
        case gfx::StencilOpType::DecrementWrap:
            return Pipeline::DecrementAndWrap;
    }
    return Pipeline::Keep;
}

struct StencilTestVisitor {
    Pipeline::CompareOp func;
    quint32 readMask;

    template <gfx::StencilFunctionType F>
    void operator()(const gfx::StencilMode::SimpleTest<F>&) {
        func = comparison(F);
        readMask = 0xFF;
    }

    template <gfx::StencilFunctionType F>
    void operator()(const gfx::StencilMode::MaskedTest<F>& test) {
        func = comparison(F);
        readMask = test.mask;
    }
};

QRhiSampler::AddressMode addressMode(gfx::TextureWrapType wrap) {
    return wrap == gfx::TextureWrapType::Clamp ? QRhiSampler::ClampToEdge : QRhiSampler::Repeat;
}

const auto clipMaskStencilMode = gfx::StencilMode{
    .test = gfx::StencilMode::Always(),
    .ref = 0,
    .mask = 0b11111111,
    .fail = gfx::StencilOpType::Keep,
    .depthFail = gfx::StencilOpType::Keep,
    .pass = gfx::StencilOpType::Replace,
};
const auto clipMaskDepthMode = gfx::DepthMode{
    .func = gfx::DepthFunctionType::Always, .mask = gfx::DepthMaskType::ReadOnly, .range = {0.0f, 1.0f}};

std::vector<uint8_t> initialClipMatrices(quint32 stride) {
    constexpr auto scale = 2.0f / util::EXTENT;
    const std::array<float, 16> wholeTarget{scale, 0, 0, 0, 0, scale, 0, 0, 0, 0, 1, 0, -1, -1, 0, 1};
    std::vector<uint8_t> result(stride);
    std::memcpy(result.data(), wholeTarget.data(), sizeof(wholeTarget));
    return result;
}

/// The software atlas, with the images of one deferred upload reaching the texture as one upload.
class DynamicTexture final : public software::DynamicTexture {
public:
    using software::DynamicTexture::DynamicTexture;

    void uploadDeferredImages(gfx::UploadPass& uploadPass) override {
        auto& target = static_cast<Texture2D&>(*texture);
        target.startBatch();
        software::DynamicTexture::uploadDeferredImages(uploadPass);
        target.submitBatch();
    }
};

} // namespace

std::size_t Context::PipelineKeyHash::operator()(const PipelineKey& key) const noexcept {
    return util::hash(key.program,
                      static_cast<std::size_t>(qHash(key.layout)),
                      key.topology,
                      key.blend,
                      key.srcColor,
                      key.dstColor,
                      key.srcAlpha,
                      key.dstAlpha,
                      key.blendOp,
                      key.colorWrite,
                      key.depthWrite,
                      key.depthOp,
                      key.stencilOp,
                      key.stencilFail,
                      key.stencilDepthFail,
                      key.stencilPass,
                      key.stencilReadMask,
                      key.stencilWriteMask,
                      key.cull,
                      key.frontFace);
}

Context::Context(RendererBackend& backend_)
    : gfx::Context(shaders::maxAttributeCountPerShader),
      backend(backend_),
      renderThread(std::this_thread::get_id()),
      clipStride(static_cast<quint32>(backend_.getRhi().ubufAligned(clipMatrixSize))),
      clipMatrices(initialClipMatrices(clipStride)) {}

Context::~Context() noexcept {
    backend.getThreadPool().runRenderJobs(true /* closeQueue */);
    performCleanup();

    if (resourceUpdates) {
        takeResourceUpdates()->release();
    }
    for (size_t i = 0; i < globalUniformBuffers.allocatedSize(); i++) {
        globalUniformBuffers.set(i, nullptr);
    }

    releaseLater(std::exchange(clipBindings, nullptr));
    for (const auto& [key, pipeline] : pipelines) {
        releaseLater(pipeline);
    }
    for (const auto& [program, layout] : layouts) {
        releaseLater(layout);
    }
    for (auto* sampler : samplers) {
        releaseLater(sampler);
    }
}

void Context::beginFrame() {
    clipMatrices.resize(clipStride);
    clipSlots.clear();

    backend.getThreadPool().runRenderJobs();
    if (backend.getFailure()) {
        return;
    }
    if (backend.getRhi().beginOffscreenFrame(&frame) != QRhi::FrameOpSuccess) {
        frame = nullptr;
        backend.fail("beginOffscreenFrame failed");
    }
}

void Context::endFrame() {
    if (resourceUpdates) {
        if (const auto commandBuffer = getCommandBuffer()) {
            commandBuffer->resourceUpdate(takeResourceUpdates());
        } else {
            takeResourceUpdates()->release();
        }
    }
    if (std::exchange(frame, nullptr)) {
        if (backend.getRhi().endOffscreenFrame() != QRhi::FrameOpSuccess) {
            backend.fail("endOffscreenFrame failed");
        }
    }
}

void Context::performCleanup() {
    stats.numDrawCalls = 0;
    stats.numFrames++;
}

QRhiCommandBuffer* Context::getCommandBuffer() const {
    return backend.getFailure() ? nullptr : frame;
}

QRhiResourceUpdateBatch* Context::getResourceUpdates() {
    if (backend.getFailure()) {
        return nullptr;
    }
    if (!resourceUpdates) {
        resourceUpdates = backend.getRhi().nextResourceUpdateBatch();
        if (!resourceUpdates) {
            backend.fail("no resource update batch");
        }
    }
    return resourceUpdates;
}

void Context::releaseLater(QRhiResource* resource) {
    if (!resource) {
        return;
    }
    if (std::this_thread::get_id() == renderThread) {
        resource->deleteLater();
    } else {
        backend.getThreadPool().runOnRenderThread([resource] { resource->deleteLater(); });
    }
}

std::unique_ptr<gfx::CommandEncoder> Context::createCommandEncoder() {
    return std::make_unique<CommandEncoder>(*this);
}

BufferResource Context::createBuffer(QRhiBuffer::Type type,
                                     QRhiBuffer::UsageFlags usage,
                                     const void* data,
                                     std::size_t size) {
    return {*this, type, usage, data, size};
}

gfx::UniqueDrawableBuilder Context::createDrawableBuilder(std::string name) {
    return std::make_unique<DrawableBuilder>(std::move(name));
}

gfx::UniformBufferPtr Context::createUniformBuffer(const void* data, std::size_t size, bool, bool) {
    return std::make_shared<UniformBuffer>(*this, data, size);
}

gfx::UniqueUniformBufferArray Context::createLayerUniformBufferArray() {
    return std::make_unique<UniformBufferArray>();
}

gfx::ShaderProgramBasePtr Context::getGenericShader(gfx::ShaderRegistry& shaders,
                                                    const std::string& name,
                                                    gfx::ProjectionVariant variant) {
    const auto shaderGroup = shaders.getShaderGroup(name);
    auto shader = shaderGroup ? shaderGroup->getOrCreateShader(*this, {}, variant) : gfx::ShaderProgramBasePtr{};
    return std::static_pointer_cast<gfx::ShaderProgramBase>(std::move(shader));
}

TileLayerGroupPtr Context::createTileLayerGroup(int32_t layerIndex, std::size_t initialCapacity, std::string name) {
    auto group = std::make_shared<TileLayerGroup>(layerIndex, initialCapacity, std::move(name));
    group->setObserver(observer);
    return group;
}

LayerGroupPtr Context::createLayerGroup(int32_t layerIndex, std::size_t initialCapacity, std::string name) {
    auto group = std::make_shared<LayerGroup>(layerIndex, initialCapacity, std::move(name));
    group->setObserver(observer);
    return group;
}

gfx::Texture2DPtr Context::createTexture2D() {
    return std::make_shared<Texture2D>(*this);
}

gfx::DynamicTexturePtr Context::createDynamicTexture(Size size, gfx::TexturePixelType pixelType) {
    return std::make_shared<DynamicTexture>(*this, size, pixelType);
}

RenderTargetPtr Context::createRenderTarget(const Size size, const gfx::TextureChannelDataType type) {
    return std::make_shared<RenderTarget>(*this, size, type);
}

void Context::resetState(gfx::DepthMode, gfx::ColorMode) {}

void Context::setDirtyState() {}

std::unique_ptr<gfx::OffscreenTexture> Context::createOffscreenTexture(Size size,
                                                                       gfx::TextureChannelDataType,
                                                                       bool depth,
                                                                       bool stencil) {
    // Map frames are 8-bit color, whatever channel type is requested, as in the software backend.
    return std::make_unique<OffscreenTexture>(*this, size, depth, stencil);
}

std::unique_ptr<gfx::OffscreenTexture> Context::createOffscreenTexture(Size size, gfx::TextureChannelDataType type) {
    return createOffscreenTexture(size, type, false, false);
}

std::unique_ptr<gfx::RenderbufferResource> Context::createRenderbufferResource(gfx::RenderbufferPixelType, Size) {
    return std::make_unique<RenderbufferResource>();
}

std::unique_ptr<gfx::DrawScopeResource> Context::createDrawScopeResource() {
    assert(false);
    return nullptr;
}

gfx::VertexAttributeArrayPtr Context::createVertexAttributeArray() const {
    return std::make_shared<software::VertexAttributeArray>();
}

void Context::clearStencilBuffer(int32_t) {
    // See `PaintParameters::clearStencil`
    assert(false);
}

bool Context::emplaceOrUpdateUniformBuffer(gfx::UniformBufferPtr& buffer,
                                           const void* data,
                                           std::size_t size,
                                           bool persistent) {
    if (buffer) {
        buffer->update(data, size);
        return false;
    }
    buffer = createUniformBuffer(data, size, persistent);
    return true;
}

void Context::bindGlobalUniformBuffers(gfx::RenderPass& renderPass) const noexcept {
    globalUniformBuffers.bindQRhi(static_cast<RenderPass&>(renderPass));
}

QRhiSampler* Context::getSampler(const gfx::Texture2D::SamplerState& state) {
    const auto index = (state.filter == gfx::TextureFilterType::Linear ? 4 : 0) |
                       (state.wrapU == gfx::TextureWrapType::Repeat ? 2 : 0) |
                       (state.wrapV == gfx::TextureWrapType::Repeat ? 1 : 0);
    auto& sampler = samplers[index];
    if (!sampler && !backend.getFailure()) {
        const auto filter = state.filter == gfx::TextureFilterType::Linear ? QRhiSampler::Linear : QRhiSampler::Nearest;
        auto* created = backend.getRhi().newSampler(
            filter, filter, QRhiSampler::None, addressMode(state.wrapU), addressMode(state.wrapV));
        if (!created->create()) {
            releaseLater(created);
            backend.fail("a sampler couldn't be created");
            return nullptr;
        }
        sampler = created;
    }
    return sampler;
}

QRhiShaderResourceBindings* Context::createBindings(const ProgramStages& stages, const BindingResources& resources) {
    QVarLengthArray<QRhiShaderResourceBinding, bindingCount> list;
    for (uint32_t binding = 0; binding < bindingCount; ++binding) {
        const auto stage = stages.bindingStages[binding];
        if (!stage) {
            continue;
        }
        const auto index = static_cast<int>(binding);
        if (binding < firstSamplerBinding) {
            list.push_back(QRhiShaderResourceBinding::uniformBuffer(index, stage, resources.buffers[binding]));
        } else {
            const auto slot = binding - firstSamplerBinding;
            list.push_back(QRhiShaderResourceBinding::sampledTexture(
                index, stage, resources.textures[slot], resources.samplers[slot]));
        }
    }
    auto* bindings = backend.getRhi().newShaderResourceBindings();
    bindings->setBindings(list.cbegin(), list.cend());
    if (!bindings->create()) {
        releaseLater(bindings);
        backend.fail("shader resource bindings couldn't be created");
        return nullptr;
    }
    return bindings;
}

QRhiShaderResourceBindings* Context::getLayout(const ShaderProgram& program) {
    auto& layout = layouts[program.getID().id()];
    if (!layout) {
        layout = createBindings(program.getStages(), {});
    }
    return layout;
}

QRhiGraphicsPipeline* Context::getPipeline(RenderPass& renderPass,
                                           const ShaderProgram& program,
                                           const QRhiVertexInputLayout& vertexLayout,
                                           gfx::DrawModeType mode,
                                           const gfx::ColorMode& colorMode,
                                           const gfx::DepthMode& depthMode,
                                           const gfx::StencilMode& stencilMode,
                                           const gfx::CullFaceMode& cullFaceMode) {
    const auto blendEnabled = !colorMode.blendFunction.is<gfx::ColorMode::Replace>();
    auto equation = gfx::ColorBlendEquationType::Add;
    auto srcFactor = gfx::ColorBlendFactorType::One;
    auto dstFactor = gfx::ColorBlendFactorType::Zero;
    if (blendEnabled) {
        apply_visitor(
            [&](const auto& blendFunction) {
                equation = gfx::ColorBlendEquationType(blendFunction.equation);
                srcFactor = blendFunction.srcFactor;
                dstFactor = blendFunction.dstFactor;
            },
            colorMode.blendFunction);
    }

    StencilTestVisitor test{Pipeline::Always, 0xFF};
    apply_visitor(test, stencilMode.test);

    auto cull = Pipeline::None;
    if (cullFaceMode.enabled) {
        switch (cullFaceMode.side) {
            case gfx::CullFaceSideType::Front:
                cull = Pipeline::Front;
                break;
            case gfx::CullFaceSideType::Back:
                cull = Pipeline::Back;
                break;
            default:
                break;
        }
    }

    const PipelineKey key{
        .program = program.getID().id(),
        .layout = vertexLayout,
        .topology = topology(mode),
        .blend = blendEnabled,
        .srcColor = blendFactor(srcFactor, false),
        .dstColor = blendFactor(dstFactor, false),
        .srcAlpha = blendFactor(srcFactor, true),
        .dstAlpha = blendFactor(dstFactor, true),
        .blendOp = blendOperation(equation),
        .colorWrite = (colorMode.mask.r ? Pipeline::R : 0) | (colorMode.mask.g ? Pipeline::G : 0) |
                      (colorMode.mask.b ? Pipeline::B : 0) | (colorMode.mask.a ? Pipeline::A : 0),
        .depthWrite = depthMode.mask == gfx::DepthMaskType::ReadWrite,
        .depthOp = comparison(depthMode.func),
        .stencilOp = test.func,
        .stencilFail = stencilOperation(stencilMode.fail),
        .stencilDepthFail = stencilOperation(stencilMode.depthFail),
        .stencilPass = stencilOperation(stencilMode.pass),
        .stencilReadMask = test.readMask,
        .stencilWriteMask = stencilMode.mask,
        .cull = cull,
        .frontFace = cullFaceMode.winding == gfx::CullFaceWindingType::CounterClockwise ? Pipeline::CCW : Pipeline::CW,
    };
    if (const auto found = pipelines.find(key); found != pipelines.end()) {
        return found->second;
    }

    auto* layout = getLayout(program);
    auto* target = renderPass.getRenderTarget();
    if (!layout || !target || backend.getFailure()) {
        return nullptr;
    }
    const auto& stages = program.getStages();
    auto* created = backend.getRhi().newGraphicsPipeline();
    created->setFlags(Pipeline::UsesScissor | Pipeline::UsesStencilRef);
    created->setShaderStages({{QRhiShaderStage::Vertex, stages.vertex}, {QRhiShaderStage::Fragment, stages.fragment}});
    created->setVertexInputLayout(key.layout);
    created->setShaderResourceBindings(layout);
    created->setRenderPassDescriptor(target->renderPassDescriptor());
    created->setTopology(key.topology);

    Pipeline::TargetBlend blend;
    blend.colorWrite = Pipeline::ColorMask::fromInt(key.colorWrite);
    blend.enable = key.blend;
    blend.srcColor = key.srcColor;
    blend.dstColor = key.dstColor;
    blend.opColor = key.blendOp;
    blend.srcAlpha = key.srcAlpha;
    blend.dstAlpha = key.dstAlpha;
    blend.opAlpha = key.blendOp;
    created->setTargetBlends({blend});

    created->setDepthTest(true);
    created->setDepthWrite(key.depthWrite);
    created->setDepthOp(key.depthOp);

    const Pipeline::StencilOpState stencil{
        .failOp = key.stencilFail,
        .depthFailOp = key.stencilDepthFail,
        .passOp = key.stencilPass,
        .compareOp = key.stencilOp,
    };
    created->setStencilTest(true);
    created->setStencilFront(stencil);
    created->setStencilBack(stencil);
    created->setStencilReadMask(key.stencilReadMask);
    created->setStencilWriteMask(key.stencilWriteMask);

    created->setCullMode(key.cull);
    created->setFrontFace(key.frontFace);

    if (!created->create()) {
        releaseLater(created);
        backend.fail("a pipeline of " + program.getName() + " couldn't be created");
        return nullptr;
    }
    pipelines.emplace(key, created);
    return created;
}

void Context::addClipTile(const UnwrappedTileID& tileID, const mat4& matrix) {
    const auto slot = static_cast<quint32>(clipMatrices.size() / clipStride);
    if (!clipSlots.emplace(tileID, slot).second) {
        return;
    }
    const auto values = util::cast<float>(matrix);
    clipMatrices.resize(clipMatrices.size() + clipStride);
    std::memcpy(clipMatrices.data() + std::size_t(slot) * clipStride, values.data(), sizeof(values));
}

void Context::prepareDraws() {
    if (!zeroVertexBuffer) {
        const std::array<uint8_t, zeroVertexSize> zero{};
        zeroVertexBuffer = createBuffer(QRhiBuffer::Static, QRhiBuffer::VertexBuffer, zero.data(), zero.size());
    }
    if (!tileVertexBuffer) {
        const auto vertices = RenderStaticData::tileVertices();
        tileVertexBuffer = createBuffer(
            QRhiBuffer::Static, QRhiBuffer::VertexBuffer, vertices.data(), vertices.bytes());
        const auto indexes = RenderStaticData::quadTriangleIndices();
        const auto widened = widenIndexes(indexes.data(), indexes.bytes());
        tileIndexBuffer = createBuffer(
            QRhiBuffer::Static, QRhiBuffer::IndexBuffer, widened.data(), widened.size() * sizeof(uint32_t));
    }
    if (!clipProgram && !createClipProgram()) {
        return;
    }

    if (clipBuffer.getSizeInBytes() < clipMatrices.size()) {
        releaseLater(std::exchange(clipBindings, nullptr));
        clipBuffer = createBuffer(QRhiBuffer::Dynamic,
                                  QRhiBuffer::UniformBuffer,
                                  nullptr,
                                  std::max(clipMatrices.size(), 2 * clipBuffer.getSizeInBytes()));
        if (!clipBuffer) {
            return;
        }
        const auto& stages = clipProgram->getStages().bindingStages;
        const auto list = {
            QRhiShaderResourceBinding::uniformBufferWithDynamicOffset(
                shaders::idClippingMaskUBO, stages[shaders::idClippingMaskUBO], clipBuffer.get(), clipMatrixSize),
            QRhiShaderResourceBinding::uniformBuffer(
                variantUBOBinding, stages[variantUBOBinding], clipProgram->getVariantBuffer()),
        };
        auto* bindings = backend.getRhi().newShaderResourceBindings();
        bindings->setBindings(list);
        if (!bindings->create()) {
            releaseLater(bindings);
            backend.fail("the clip mask bindings couldn't be created");
            return;
        }
        clipBindings = bindings;
    }
    clipBuffer.update(clipMatrices.data(), clipMatrices.size(), /*offset=*/0);
}

bool Context::createClipProgram() {
    clipGroup = std::make_unique<ShaderGroup<shaders::BuiltIn::ClippingMaskProgram>>();
    clipProgram = std::static_pointer_cast<ShaderProgram>(clipGroup->getOrCreateShader(*this, {}, gfx::ProjectionVariant::Mercator));
    if (!clipProgram) {
        backend.fail("the clip mask program can't be created");
        return false;
    }
    // The tile matrices share one buffer, read at a dynamic offset, so its pipelines need that layout.
    const auto& stages = clipProgram->getStages().bindingStages;
    auto* layout = backend.getRhi().newShaderResourceBindings();
    layout->setBindings({
        QRhiShaderResourceBinding::uniformBufferWithDynamicOffset(
            shaders::idClippingMaskUBO, stages[shaders::idClippingMaskUBO], nullptr, clipMatrixSize),
        QRhiShaderResourceBinding::uniformBuffer(variantUBOBinding, stages[variantUBOBinding], nullptr),
    });
    if (!layout->create()) {
        releaseLater(layout);
        backend.fail("the clip mask layout couldn't be created");
        return false;
    }
    layouts[clipProgram->getID().id()] = layout;
    return true;
}

bool Context::bindClipMask(RenderPass& renderPass) {
    auto* commandBuffer = renderPass.getCommandBuffer();
    if (!commandBuffer || !clipProgram || !clipBindings) {
        backend.fail("the clip masks weren't prepared");
        return false;
    }
    QRhiVertexInputLayout layout;
    layout.setBindings({QRhiVertexInputBinding(sizeof(int16_t) * 2)});
    layout.setAttributes({QRhiVertexInputAttribute(0, 0, *vertexInputFormat(gfx::AttributeDataType::Short2), 0)});
    auto* pipeline = getPipeline(renderPass,
                                 *clipProgram,
                                 layout,
                                 gfx::DrawModeType::Triangles,
                                 gfx::ColorMode::disabled(),
                                 clipMaskDepthMode,
                                 clipMaskStencilMode,
                                 gfx::CullFaceMode::disabled());
    if (!pipeline) {
        return false;
    }
    commandBuffer->setGraphicsPipeline(pipeline);
    commandBuffer->setViewport(renderPass.getViewport(clipMaskDepthMode.range));
    commandBuffer->setScissor(renderPass.getFullScissor());
    return true;
}

void Context::drawClipMask(QRhiCommandBuffer& commandBuffer, quint32 slot, int32_t stencilRef) {
    const QRhiCommandBuffer::DynamicOffset offset{static_cast<int>(shaders::idClippingMaskUBO), slot * clipStride};
    commandBuffer.setShaderResources(clipBindings, 1, &offset);
    const QRhiCommandBuffer::VertexInput input{tileVertexBuffer.get(), 0};
    commandBuffer.setVertexInput(0, 1, &input, tileIndexBuffer.get(), 0, QRhiCommandBuffer::IndexUInt32);
    commandBuffer.setStencilRef(static_cast<quint32>(stencilRef));
    commandBuffer.drawIndexed(6);
    stats.numDrawCalls++;
    stats.totalDrawCalls++;
}

bool Context::renderTileClippingMasks(gfx::RenderPass& renderPass_, const std::map<UnwrappedTileID, int32_t>& tiles) {
    auto& renderPass = static_cast<RenderPass&>(renderPass_);
    if (!bindClipMask(renderPass)) {
        return false;
    }
    auto& commandBuffer = *renderPass.getCommandBuffer();
    for (const auto& [tileID, stencilRef] : tiles) {
        const auto slot = clipSlots.find(tileID);
        if (slot == clipSlots.end()) {
            backend.fail("a clip mask tile wasn't prepared");
            return false;
        }
        drawClipMask(commandBuffer, slot->second, stencilRef);
    }
    return true;
}

void Context::clearStencil(gfx::RenderPass& renderPass_) {
    auto& renderPass = static_cast<RenderPass&>(renderPass_);
    if (bindClipMask(renderPass)) {
        drawClipMask(*renderPass.getCommandBuffer(), /*slot=*/0, /*stencilRef=*/0);
    }
}

} // namespace qrhi
} // namespace mln
