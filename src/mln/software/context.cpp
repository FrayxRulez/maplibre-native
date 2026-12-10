#include <mln/software/context.hpp>

#include <mln/software/command_encoder.hpp>
#include <mln/software/drawable_builder.hpp>
#include <mln/software/dynamic_texture.hpp>
#include <mln/software/layer_group.hpp>
#include <mln/software/offscreen_texture.hpp>
#include <mln/software/render_pass.hpp>
#include <mln/software/renderer_backend.hpp>
#include <mln/software/texture2d.hpp>
#include <mln/software/upload_pass.hpp>
#include <mln/software/vertex_attribute.hpp>
#include <mln/gfx/shader_group.hpp>
#include <mln/gfx/shader_registry.hpp>
#include <mln/renderer/render_static_data.hpp>
#include <mln/renderer/render_target.hpp>
#include <mln/shaders/shader_program_base.hpp>
#include <mln/shaders/software/clipping_mask.hpp>
#include <mln/shaders/software/shader_program.hpp>

#include <cassert>

namespace mln {
namespace software {

Context::Context(RendererBackend& backend_)
    : gfx::Context(static_cast<uint32_t>(maxAttributes)),
      backend(backend_) {}

Context::~Context() noexcept {
    backend.getThreadPool().runRenderJobs(true /* closeQueue */);
    performCleanup();

    clipMaskShader.reset();
    for (size_t i = 0; i < globalUniformBuffers.allocatedSize(); i++) {
        globalUniformBuffers.set(i, nullptr);
    }
}

void Context::beginFrame() {
    backend.getThreadPool().runRenderJobs();
}

void Context::endFrame() {}

void Context::performCleanup() {
    stats.numDrawCalls = 0;
    stats.numFrames++;
}

std::unique_ptr<gfx::CommandEncoder> Context::createCommandEncoder() {
    return std::make_unique<CommandEncoder>(*this);
}

BufferResource Context::createBuffer(const void* data, std::size_t size) {
    return {*this, data, size};
}

gfx::UniqueDrawableBuilder Context::createDrawableBuilder(std::string name) {
    return std::make_unique<DrawableBuilder>(std::move(name));
}

gfx::UniformBufferPtr Context::createUniformBuffer(const void* data, std::size_t size, bool, bool) {
    return std::make_shared<UniformBuffer>(createBuffer(data, size));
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
    // The rasterizer draws 8-bit color, whatever channel type is requested.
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
    return std::make_shared<VertexAttributeArray>();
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
    globalUniformBuffers.bindSoftware(static_cast<RenderPass&>(renderPass));
}

const BufferResource& Context::getTileVertexBuffer() {
    if (!tileVertexBuffer) {
        const auto vertices = RenderStaticData::tileVertices();
        tileVertexBuffer.emplace(createBuffer(vertices.data(), vertices.bytes()));
    }
    return *tileVertexBuffer;
}

const BufferResource& Context::getTileIndexBuffer() {
    if (!tileIndexBuffer) {
        const auto indexes = RenderStaticData::quadTriangleIndices();
        tileIndexBuffer.emplace(createBuffer(indexes.data(), indexes.bytes()));
    }
    return *tileIndexBuffer;
}

namespace {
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
} // namespace

bool Context::renderTileClippingMasks(gfx::RenderPass& renderPass,
                                      RenderStaticData& staticData,
                                      const std::vector<shaders::ClipUBO>& tileUBOs) {
    if (!clipMaskShader) {
        if (const auto group = staticData.shaders->getShaderGroup("ClippingMaskProgram")) {
            clipMaskShader = std::static_pointer_cast<gfx::ShaderProgramBase>(group->getOrCreateShader(*this, {}, gfx::ProjectionVariant::Mercator));
        }
    }
    if (!clipMaskShader) {
        assert(!"Failed to create shader for clip masking");
        return false;
    }

    using ClipSource = shaders::ShaderSource<shaders::BuiltIn::ClippingMaskProgram, gfx::Backend::Type::Software>;
    const auto& program = static_cast<const ShaderProgram&>(*clipMaskShader).getProgram();
    const auto& vertices = getTileVertexBuffer();
    const auto& indexes = getTileIndexBuffer();

    ShaderInputs inputs;
    inputs.attributes[ClipSource::attributes[0].index] = {
        .data = vertices.data(),
        .size = vertices.getSizeInBytes(),
        .stride = sizeof(int16_t) * 2,
        .offset = 0,
        .vertexOffset = 0,
        .type = ClipSource::attributes[0].dataType,
        .elementSize = gfx::VertexAttribute::getStrideOf(ClipSource::attributes[0].dataType),
        .bound = true,
    };
    inputs.uniformSizes[shaders::idClippingMaskUBO] = sizeof(shaders::ClipUBO);

    const DrawCall call{
        .mode = gfx::DrawModeType::Triangles,
        .indices = reinterpret_cast<const uint16_t*>(indexes.data()),
        .indexCount = indexes.getSizeInBytes() / sizeof(uint16_t),
        .indexOffset = 0,
        .indexLength = indexes.getSizeInBytes() / sizeof(uint16_t),
        .baseVertex = 0,
        .vertexCount = vertices.getSizeInBytes() / (sizeof(int16_t) * 2),
    };
    DrawState state{
        .color = gfx::ColorMode::disabled(),
        .depth = clipMaskDepthMode,
        .stencil = clipMaskStencilMode,
        .cull = gfx::CullFaceMode::disabled(),
    };

    const auto& framebuffer = static_cast<RenderPass&>(renderPass).getFramebuffer();
    for (const auto& tileUBO : tileUBOs) {
        inputs.uniforms[shaders::idClippingMaskUBO] = reinterpret_cast<const uint8_t*>(&tileUBO);
        state.stencil.ref = static_cast<int32_t>(tileUBO.stencil_ref);
        rasterizer.draw(framebuffer, state, program, inputs, call);
    }

    stats.numDrawCalls += static_cast<int>(tileUBOs.size());
    stats.totalDrawCalls += static_cast<int>(tileUBOs.size());
    return true;
}

} // namespace software
} // namespace mln
