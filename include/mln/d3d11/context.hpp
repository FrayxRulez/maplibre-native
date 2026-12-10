#pragma once

#include <mln/d3d11/buffer_resource.hpp>
#include <mln/d3d11/d3d11.hpp>
#include <mln/d3d11/uniform_buffer.hpp>
#include <mln/gfx/color_mode.hpp>
#include <mln/gfx/context.hpp>
#include <mln/gfx/depth_mode.hpp>
#include <mln/gfx/globe_clip_mask.hpp>
#include <mln/gfx/stencil_mode.hpp>
#include <mln/gfx/texture2d.hpp>
#include <mln/util/containers.hpp>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace mln {

class ProgramParameters;
class RenderStaticData;

namespace gfx {
class CullFaceMode;
} // namespace gfx

namespace shaders {
struct ClipUBO;
enum class BuiltIn;
} // namespace shaders

namespace d3d11 {

class RendererBackend;
class ShaderProgram;

using UniqueShaderProgram = std::unique_ptr<ShaderProgram>;

class Context final : public gfx::Context {
public:
    Context(RendererBackend&);
    ~Context() noexcept override;
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;

    RendererBackend& getBackend() const { return backend; }
    ID3D11Device* getDevice() const;
    ID3D11DeviceContext* getDeviceContext() const;

    void beginFrame() override;
    void endFrame() override;
    void performCleanup() override;
    void reduceMemoryUsage() override {}

    std::unique_ptr<gfx::CommandEncoder> createCommandEncoder() override;

    BufferResource createBuffer(const void* data, std::size_t size, UINT bindFlags, bool dynamic) const;

    UniqueShaderProgram createProgram(shaders::BuiltIn shaderID,
                                      std::string name,
                                      std::string_view source,
                                      const ProgramParameters& programParameters,
                                      const mln::unordered_map<std::string, std::string>& additionalDefines);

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
    void setDirtyState() override;
    void releaseGlobeClipMasks() override { globeClipMeshes.clear(); }

    std::unique_ptr<gfx::OffscreenTexture> createOffscreenTexture(Size, gfx::TextureChannelDataType, bool, bool);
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

    // State objects are immutable in D3D11, so equal descriptions share one object for the context's lifetime.
    ID3D11BlendState* getBlendState(const gfx::ColorMode&);
    ID3D11DepthStencilState* getDepthStencilState(const gfx::DepthMode&, const gfx::StencilMode&);
    ID3D11RasterizerState* getRasterizerState(const gfx::CullFaceMode&);
    ID3D11SamplerState* getSamplerState(gfx::TextureFilterType, gfx::TextureWrapType, gfx::TextureWrapType);

    /// The standard tile quad (+/- `util::EXTENT`) and its indexes.
    const BufferResource& getTileVertexBuffer();
    const BufferResource& getTileIndexBuffer();

    /// Bound with a zero stride to attributes a drawable does not provide, so they read zero.
    const BufferResource& getZeroVertexBuffer();

    bool renderTileClippingMasks(gfx::RenderPass&, RenderStaticData&, const std::vector<shaders::ClipUBO>&);
    bool renderGlobeTileClippingMasks(gfx::RenderPass&, RenderStaticData&, const std::vector<gfx::GlobeClipMask>&);

private:
    RendererBackend& backend;

    std::optional<BufferResource> tileVertexBuffer;
    std::optional<BufferResource> tileIndexBuffer;
    std::optional<BufferResource> zeroVertexBuffer;

    gfx::ShaderProgramBasePtr clipMaskShader;
    std::optional<BufferResource> clipMaskUniformBuffer;

    struct GlobeClipMesh {
        BufferResource vertices;
        BufferResource indices;
        UINT indexCount;
    };
    gfx::ShaderProgramBasePtr globeClipMaskShader;
    std::optional<BufferResource> globeClipMaskUniformBuffer;
    /// One mesh per zoom, pole row and border; the projection block is uploaded per tile.
    std::map<std::tuple<uint8_t, bool, bool, bool>, GlobeClipMesh> globeClipMeshes;

    mln::unordered_map<std::size_t, ComPtr<ID3D11BlendState>> blendStates;
    mln::unordered_map<std::size_t, ComPtr<ID3D11DepthStencilState>> depthStencilStates;
    mln::unordered_map<std::size_t, ComPtr<ID3D11RasterizerState>> rasterizerStates;
    mln::unordered_map<std::size_t, ComPtr<ID3D11SamplerState>> samplerStates;

    UniformBufferArray globalUniformBuffers;
};

} // namespace d3d11
} // namespace mln
