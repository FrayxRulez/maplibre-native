#pragma once

#include <mln/gfx/context.hpp>
#include <mln/gfx/gfx_types.hpp>
#include <mln/gfx/texture2d.hpp>
#include <mln/gfx/vertex_attribute.hpp>
#include <mln/qrhi/buffer_resource.hpp>
#include <mln/qrhi/uniform_buffer.hpp>
#include <mln/shaders/qrhi/shader_program.hpp>
#include <mln/tile/tile_id.hpp>

#include <rhi/qrhi.h>

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace mln {
namespace gfx {
class ColorMode;
class CullFaceMode;
class DepthMode;
class ShaderGroup;
class StencilMode;
} // namespace gfx

namespace qrhi {

class RenderPass;
class RendererBackend;

/// The resources of a program's bindings: the draw UBOs and the variant block by binding, then each sampler slot.
struct BindingResources {
    std::array<QRhiBuffer*, firstSamplerBinding> buffers{};
    std::array<QRhiTexture*, shaders::maxTextureCountPerShader> textures{};
    std::array<QRhiSampler*, shaders::maxTextureCountPerShader> samplers{};
};

class Context final : public gfx::Context {
public:
    Context(RendererBackend&);
    ~Context() noexcept override;
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;

    RendererBackend& getBackend() const { return backend; }

    void beginFrame() override;
    void endFrame() override;
    void performCleanup() override;
    void reduceMemoryUsage() override {}

    /// Null outside a frame and once the backend failed.
    QRhiCommandBuffer* getCommandBuffer() const;

    /// Collects writes until a pass begins or the frame ends; null once the backend failed.
    QRhiResourceUpdateBatch* getResourceUpdates();
    QRhiResourceUpdateBatch* takeResourceUpdates() { return std::exchange(resourceUpdates, nullptr); }

    /// Deletes on the render thread, at the frame's end within one; other threads post it to the render jobs.
    void releaseLater(QRhiResource*);

    std::unique_ptr<gfx::CommandEncoder> createCommandEncoder() override;

    BufferResource createBuffer(QRhiBuffer::Type, QRhiBuffer::UsageFlags, const void* data, std::size_t size);

    gfx::UniqueDrawableBuilder createDrawableBuilder(std::string name) override;
    gfx::UniformBufferPtr createUniformBuffer(const void* data,
                                              std::size_t size,
                                              bool persistent = false,
                                              bool ssbo = false) override;
    gfx::UniqueUniformBufferArray createLayerUniformBufferArray() override;
    gfx::ShaderProgramBasePtr getGenericShader(gfx::ShaderRegistry&,
                                               const std::string& name,
                                               gfx::ProjectionVariant) override;
    TileLayerGroupPtr createTileLayerGroup(int32_t layerIndex, std::size_t initialCapacity, std::string name) override;
    LayerGroupPtr createLayerGroup(int32_t layerIndex, std::size_t initialCapacity, std::string name) override;
    gfx::Texture2DPtr createTexture2D() override;
    gfx::DynamicTexturePtr createDynamicTexture(Size size, gfx::TexturePixelType pixelType) override;
    RenderTargetPtr createRenderTarget(const Size size, const gfx::TextureChannelDataType type) override;

    void resetState(gfx::DepthMode depthMode, gfx::ColorMode colorMode) override;
    void releaseGlobeClipMasks() override {}
    void setDirtyState() override;

    std::unique_ptr<gfx::OffscreenTexture> createOffscreenTexture(Size,
                                                                  gfx::TextureChannelDataType,
                                                                  bool depth,
                                                                  bool stencil);
    std::unique_ptr<gfx::OffscreenTexture> createOffscreenTexture(Size, gfx::TextureChannelDataType) override;
    std::unique_ptr<gfx::RenderbufferResource> createRenderbufferResource(gfx::RenderbufferPixelType,
                                                                          Size size) override;
    std::unique_ptr<gfx::DrawScopeResource> createDrawScopeResource() override;
    gfx::VertexAttributeArrayPtr createVertexAttributeArray() const override;

#if !defined(NDEBUG)
    void visualizeStencilBuffer() override {}
    void visualizeDepthBuffer(float) override {}
#endif

    void clearStencilBuffer(int32_t) override;

    bool emplaceOrUpdateUniformBuffer(gfx::UniformBufferPtr&,
                                      const void* data,
                                      std::size_t size,
                                      bool persistent) override;

    const gfx::UniformBufferArray& getGlobalUniformBuffers() const override { return globalUniformBuffers; }
    gfx::UniformBufferArray& mutableGlobalUniformBuffers() override { return globalUniformBuffers; }
    void bindGlobalUniformBuffers(gfx::RenderPass&) const noexcept override;
    void unbindGlobalUniformBuffers(gfx::RenderPass&) const noexcept override {}

    /// One per sampler state, kept for the context's lifetime; null once its creation failed.
    QRhiSampler* getSampler(const gfx::Texture2D::SamplerState&);

    /// Bindings of the program's stages; null resources describe only a layout for creating pipelines.
    QRhiShaderResourceBindings* createBindings(const ProgramStages&, const BindingResources&);

    /// Equal programs, vertex layouts and fixed-function states share a pipeline; viewport, scissor and stencil
    /// reference are set per draw. Null, with the backend failed, when it can't be created.
    QRhiGraphicsPipeline* getPipeline(RenderPass&,
                                      const ShaderProgram&,
                                      const QRhiVertexInputLayout&,
                                      gfx::DrawModeType,
                                      const gfx::ColorMode&,
                                      const gfx::DepthMode&,
                                      const gfx::StencilMode&,
                                      const gfx::CullFaceMode&);

    /// Read by every input a draw has no data for; created before the first pass.
    QRhiBuffer* getZeroVertexBuffer() const { return zeroVertexBuffer.get(); }

    /// Keeps a stencil tile's matrix for this frame's clip masks, once per tile.
    void addClipTile(const UnwrappedTileID&, const mat4&);

    /// Writes what this frame's draws read, before a pass begins: the clip masks' matrices and the shared vertices.
    void prepareDraws();

    /// Draws each tile's quad into the stencil with its reference, from the matrices its layer group prepared.
    bool renderTileClippingMasks(gfx::RenderPass&, const std::map<UnwrappedTileID, int32_t>&);

    /// Writes zero to the whole stencil, as a pass can't clear it alone.
    void clearStencil(gfx::RenderPass&);

private:
    struct PipelineKey {
        int64_t program;
        QRhiVertexInputLayout layout;
        QRhiGraphicsPipeline::Topology topology;
        bool blend;
        QRhiGraphicsPipeline::BlendFactor srcColor;
        QRhiGraphicsPipeline::BlendFactor dstColor;
        QRhiGraphicsPipeline::BlendFactor srcAlpha;
        QRhiGraphicsPipeline::BlendFactor dstAlpha;
        QRhiGraphicsPipeline::BlendOp blendOp;
        int colorWrite;
        bool depthWrite;
        QRhiGraphicsPipeline::CompareOp depthOp;
        QRhiGraphicsPipeline::CompareOp stencilOp;
        QRhiGraphicsPipeline::StencilOp stencilFail;
        QRhiGraphicsPipeline::StencilOp stencilDepthFail;
        QRhiGraphicsPipeline::StencilOp stencilPass;
        quint32 stencilReadMask;
        quint32 stencilWriteMask;
        QRhiGraphicsPipeline::CullMode cull;
        QRhiGraphicsPipeline::FrontFace frontFace;

        bool operator==(const PipelineKey&) const = default;
    };
    struct PipelineKeyHash {
        std::size_t operator()(const PipelineKey&) const noexcept;
    };

    QRhiShaderResourceBindings* getLayout(const ShaderProgram&);
    bool createClipProgram();
    bool bindClipMask(RenderPass&);
    void drawClipMask(QRhiCommandBuffer&, quint32 slot, int32_t stencilRef);

    RendererBackend& backend;
    const std::thread::id renderThread;

    QRhiCommandBuffer* frame = nullptr;
    QRhiResourceUpdateBatch* resourceUpdates = nullptr;

    UniformBufferArray globalUniformBuffers;

    std::array<QRhiSampler*, 8> samplers{};
    std::unordered_map<int64_t, QRhiShaderResourceBindings*> layouts;
    std::unordered_map<PipelineKey, QRhiGraphicsPipeline*, PipelineKeyHash> pipelines;

    BufferResource zeroVertexBuffer;
    BufferResource tileVertexBuffer;
    BufferResource tileIndexBuffer;

    std::unique_ptr<gfx::ShaderGroup> clipGroup;
    std::shared_ptr<ShaderProgram> clipProgram;
    const quint32 clipStride;
    // The matrices of this frame's stencil tiles, a slot of `clipStride` bytes each; slot 0 covers the whole target.
    std::vector<uint8_t> clipMatrices;
    std::map<UnwrappedTileID, quint32> clipSlots;
    BufferResource clipBuffer;
    QRhiShaderResourceBindings* clipBindings = nullptr;
};

} // namespace qrhi
} // namespace mln
