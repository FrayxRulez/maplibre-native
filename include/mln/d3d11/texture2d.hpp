#pragma once

#include <mln/d3d11/d3d11.hpp>
#include <mln/gfx/texture2d.hpp>
#include <mln/util/image.hpp>

#include <memory>

namespace mln {
namespace d3d11 {

class Context;
class RenderPass;

class Texture2D : public gfx::Texture2D {
public:
    Texture2D(Context&);
    ~Texture2D() override;

    gfx::Texture2D& setSamplerConfiguration(const SamplerState&) noexcept override;
    gfx::Texture2D& setFormat(gfx::TexturePixelType, gfx::TextureChannelDataType) noexcept override;
    gfx::Texture2D& setSize(Size size_) noexcept override;
    gfx::Texture2D& setImage(std::shared_ptr<PremultipliedImage>) noexcept override;

    gfx::TexturePixelType getFormat() const noexcept override { return pixelFormat; }
    Size getSize() const noexcept override { return size; }
    size_t getDataSize() const noexcept override;
    size_t getPixelStride() const noexcept override;
    size_t numChannels() const noexcept override;

    void create() override;
    void upload(const void* pixelData, const Size& size_) override;
    void uploadSubRegion(const void* pixelData, const Size& size, uint16_t xOffset, uint16_t yOffset) noexcept override;
    void upload() override;
    bool needsUpload() const noexcept override { return !!image; }

    /// Also allow binding as a render target.
    void setRenderTarget(bool value) noexcept;

    ID3D11Texture2D* getTexture() const noexcept { return texture.Get(); }
    ID3D11RenderTargetView* getRenderTargetView() const noexcept { return renderTargetView.Get(); }

    void bind(RenderPass&, int32_t location);

private:
    DXGI_FORMAT getDXGIFormat() const noexcept;
    void createTexture();
    void destroyTexture() noexcept;

    Context& context;
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> shaderResourceView;
    ComPtr<ID3D11RenderTargetView> renderTargetView;
    ID3D11SamplerState* samplerState_ = nullptr;

    Size size{0, 0};
    gfx::TexturePixelType pixelFormat{gfx::TexturePixelType::RGBA};
    gfx::TextureChannelDataType channelType{gfx::TextureChannelDataType::UnsignedByte};
    SamplerState samplerState{};
    std::shared_ptr<PremultipliedImage> image;
    bool renderTarget = false;
    bool textureDirty = true;
    bool samplerStateDirty = true;
};

} // namespace d3d11
} // namespace mln
