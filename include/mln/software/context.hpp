#pragma once

#include <mln/gfx/context.hpp>
#include <mln/gfx/texture2d.hpp>
#include <mln/software/buffer_resource.hpp>
#include <mln/software/rasterizer.hpp>
#include <mln/software/uniform_buffer.hpp>

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace mln {

class RenderStaticData;

namespace shaders {
struct ClipUBO;
} // namespace shaders

namespace software {

class RendererBackend;

/// The device of the software backend: it creates the resources and owns the rasterizer that draws them. One per
/// renderer, used on its render thread only, except for the creation of textures, which workers may do.
class Context final : public gfx::Context {
public:
    Context(RendererBackend&);
    ~Context() noexcept override;
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;

    RendererBackend& getBackend() const { return backend; }

    /// Draws the segments of this context's drawables; its scratch storage is never shared with another renderer.
    Rasterizer& getRasterizer() { return rasterizer; }

    void beginFrame() override;
    void endFrame() override;
    void performCleanup() override;
    void reduceMemoryUsage() override {}

    std::unique_ptr<gfx::CommandEncoder> createCommandEncoder() override;

    BufferResource createBuffer(const void* data, std::size_t size);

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

    /// The standard tile quad (0 to `util::EXTENT`) and its indexes.
    const BufferResource& getTileVertexBuffer();
    const BufferResource& getTileIndexBuffer();

    bool renderTileClippingMasks(gfx::RenderPass&, RenderStaticData&, const std::vector<shaders::ClipUBO>&);

private:
    RendererBackend& backend;
    Rasterizer rasterizer;

    std::optional<BufferResource> tileVertexBuffer;
    std::optional<BufferResource> tileIndexBuffer;

    gfx::ShaderProgramBasePtr clipMaskShader;

    UniformBufferArray globalUniformBuffers;
};

} // namespace software
} // namespace mln
