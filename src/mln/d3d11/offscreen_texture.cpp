#include <mln/d3d11/offscreen_texture.hpp>

#include <mln/d3d11/context.hpp>
#include <mln/d3d11/renderable_resource.hpp>
#include <mln/d3d11/texture2d.hpp>

#include <cassert>
#include <cstring>
#include <new>

namespace mln {
namespace d3d11 {

class OffscreenTextureResource final : public RenderableResource {
public:
    OffscreenTextureResource(Context& context_, const Size size_, const gfx::TextureChannelDataType type, bool depth, bool stencil)
        : context(context_),
          size(size_) {
        assert(!size.isEmpty());
        colorTexture = context.createTexture2D();
        colorTexture->setSize(size);
        colorTexture->setFormat(gfx::TexturePixelType::RGBA, type);
        colorTexture->setSamplerConfiguration({.filter = gfx::TextureFilterType::Linear,
                                               .wrapU = gfx::TextureWrapType::Clamp,
                                               .wrapV = gfx::TextureWrapType::Clamp});
        static_cast<Texture2D&>(*colorTexture).setRenderTarget(true);

        // D3D11 has no separate depth and stencil targets, so either request gets the combined format.
        if (depth || stencil) {
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = size.width;
            desc.Height = size.height;
            desc.MipLevels = 1;
            desc.ArraySize = 1;
            desc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
            desc.SampleDesc.Count = 1;
            desc.Usage = D3D11_USAGE_DEFAULT;
            desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
            auto* device = context.getDevice();
            if (FAILED(device->CreateTexture2D(&desc, nullptr, &depthStencilTexture)) ||
                FAILED(device->CreateDepthStencilView(depthStencilTexture.Get(), nullptr, &depthStencilView))) {
                throw std::bad_alloc();
            }
        }

        context.renderingStats().numFrameBuffers++;
    }

    ~OffscreenTextureResource() noexcept override { context.renderingStats().numFrameBuffers--; }

    void bind() override { colorTexture->create(); }

    ID3D11RenderTargetView* getRenderTargetView() const override {
        return static_cast<Texture2D&>(*colorTexture).getRenderTargetView();
    }

    ID3D11DepthStencilView* getDepthStencilView() const override { return depthStencilView.Get(); }

    Size getSize() const override { return size; }

    PremultipliedImage readStillImage() {
        auto* source = static_cast<Texture2D&>(*colorTexture).getTexture();
        assert(source);

        D3D11_TEXTURE2D_DESC desc{};
        source->GetDesc(&desc);
        desc.Usage = D3D11_USAGE_STAGING;
        desc.BindFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        desc.MiscFlags = 0;

        ComPtr<ID3D11Texture2D> staging;
        if (FAILED(context.getDevice()->CreateTexture2D(&desc, nullptr, &staging))) {
            throw std::bad_alloc();
        }

        auto* deviceContext = context.getDeviceContext();
        deviceContext->CopyResource(staging.Get(), source);

        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(deviceContext->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) {
            return {};
        }

        const auto rowBytes = size.width * colorTexture->getPixelStride();
        auto data = std::make_unique<uint8_t[]>(colorTexture->getDataSize());
        for (uint32_t y = 0; y < size.height; y++) {
            std::memcpy(data.get() + y * rowBytes, static_cast<const uint8_t*>(mapped.pData) + y * mapped.RowPitch, rowBytes);
        }
        deviceContext->Unmap(staging.Get(), 0);

        return {size, std::move(data)};
    }

    gfx::Texture2DPtr& getTexture() {
        assert(colorTexture);
        return colorTexture;
    }

private:
    Context& context;
    const Size size;
    gfx::Texture2DPtr colorTexture;
    ComPtr<ID3D11Texture2D> depthStencilTexture;
    ComPtr<ID3D11DepthStencilView> depthStencilView;
};

OffscreenTexture::OffscreenTexture(
    Context& context, const Size size_, const gfx::TextureChannelDataType type, bool depth, bool stencil)
    : gfx::OffscreenTexture(size_, std::make_unique<OffscreenTextureResource>(context, size_, type, depth, stencil)) {}

PremultipliedImage OffscreenTexture::readStillImage() {
    return getResource<OffscreenTextureResource>().readStillImage();
}

const gfx::Texture2DPtr& OffscreenTexture::getTexture() {
    return getResource<OffscreenTextureResource>().getTexture();
}

} // namespace d3d11
} // namespace mln
