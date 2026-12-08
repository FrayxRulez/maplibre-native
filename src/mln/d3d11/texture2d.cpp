#include <mln/d3d11/texture2d.hpp>

#include <mln/d3d11/context.hpp>
#include <mln/d3d11/render_pass.hpp>

#include <cassert>
#include <new>

namespace mln {
namespace d3d11 {

Texture2D::Texture2D(Context& context_)
    : context(context_) {}

Texture2D::~Texture2D() {
    destroyTexture();
}

gfx::Texture2D& Texture2D::setSamplerConfiguration(const SamplerState& samplerState_) noexcept {
    if (samplerState.filter == samplerState_.filter && samplerState.wrapU == samplerState_.wrapU &&
        samplerState.wrapV == samplerState_.wrapV) {
        return *this;
    }
    samplerState = samplerState_;
    samplerStateDirty = true;
    return *this;
}

gfx::Texture2D& Texture2D::setFormat(gfx::TexturePixelType pixelFormat_,
                                     gfx::TextureChannelDataType channelType_) noexcept {
    if (pixelFormat_ == pixelFormat && channelType_ == channelType) {
        return *this;
    }
    destroyTexture();
    pixelFormat = pixelFormat_;
    channelType = channelType_;
    textureDirty = true;
    return *this;
}

gfx::Texture2D& Texture2D::setSize(Size size_) noexcept {
    if (size_ == size) {
        return *this;
    }
    destroyTexture();
    size = size_;
    textureDirty = true;
    return *this;
}

gfx::Texture2D& Texture2D::setImage(std::shared_ptr<PremultipliedImage> image_) noexcept {
    image = std::move(image_);
    return *this;
}

void Texture2D::setRenderTarget(bool value) noexcept {
    if (value != renderTarget) {
        destroyTexture();
        renderTarget = value;
        textureDirty = true;
    }
}

size_t Texture2D::getDataSize() const noexcept {
    return size.width * size.height * getPixelStride(); // NOLINT(clang-analyzer-optin.cplusplus.VirtualCall)
}

size_t Texture2D::getPixelStride() const noexcept {
    switch (channelType) {
        case gfx::TextureChannelDataType::UnsignedByte:
            return 1 * numChannels(); // NOLINT(clang-analyzer-optin.cplusplus.VirtualCall)
        case gfx::TextureChannelDataType::HalfFloat:
            return 2 * numChannels(); // NOLINT(clang-analyzer-optin.cplusplus.VirtualCall)
        case gfx::TextureChannelDataType::Float:
            return 4 * numChannels(); // NOLINT(clang-analyzer-optin.cplusplus.VirtualCall)
    }
    return 0;
}

size_t Texture2D::numChannels() const noexcept {
    switch (pixelFormat) {
        case gfx::TexturePixelType::RGBA:
            return 4;
        case gfx::TexturePixelType::Alpha:
        case gfx::TexturePixelType::Stencil:
        case gfx::TexturePixelType::Depth:
            return 1;
        default:
            return 0;
    }
}

DXGI_FORMAT Texture2D::getDXGIFormat() const noexcept {
    // The shaders read single-channel textures through `.a`, so 8-bit alpha has to be A8 rather than R8.
    switch (channelType) {
        case gfx::TextureChannelDataType::UnsignedByte:
            switch (pixelFormat) {
                case gfx::TexturePixelType::RGBA:
                    return DXGI_FORMAT_R8G8B8A8_UNORM;
                case gfx::TexturePixelType::Alpha:
                    return DXGI_FORMAT_A8_UNORM;
                default:
                    break;
            }
            break;
        case gfx::TextureChannelDataType::HalfFloat:
            switch (pixelFormat) {
                case gfx::TexturePixelType::RGBA:
                    return DXGI_FORMAT_R16G16B16A16_FLOAT;
                case gfx::TexturePixelType::Alpha:
                    return DXGI_FORMAT_R16_FLOAT;
                default:
                    break;
            }
            break;
        case gfx::TextureChannelDataType::Float:
            switch (pixelFormat) {
                case gfx::TexturePixelType::RGBA:
                    return DXGI_FORMAT_R32G32B32A32_FLOAT;
                case gfx::TexturePixelType::Alpha:
                    return DXGI_FORMAT_R32_FLOAT;
                default:
                    break;
            }
            break;
    }
    assert(false);
    return DXGI_FORMAT_UNKNOWN;
}

void Texture2D::createTexture() {
    if (size.isEmpty()) {
        return;
    }
    destroyTexture();

    const auto format = getDXGIFormat();
    if (format == DXGI_FORMAT_UNKNOWN) {
        return;
    }

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = size.width;
    desc.Height = size.height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = format;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | (renderTarget ? D3D11_BIND_RENDER_TARGET : 0);

    auto* device = context.getDevice();
    if (FAILED(device->CreateTexture2D(&desc, nullptr, &texture)) ||
        FAILED(device->CreateShaderResourceView(texture.Get(), nullptr, &shaderResourceView)) ||
        (renderTarget && FAILED(device->CreateRenderTargetView(texture.Get(), nullptr, &renderTargetView)))) {
        texture.Reset();
        shaderResourceView.Reset();
        renderTargetView.Reset();
        throw std::bad_alloc();
    }

    textureDirty = false;
    context.threadSafeAccessRenderingStats([&](gfx::RenderingStats& stats) {
        stats.numCreatedTextures++;
        stats.numActiveTextures++;
        stats.memTextures += static_cast<int>(getDataSize());
    });
}

void Texture2D::destroyTexture() noexcept {
    if (!texture) {
        return;
    }
    renderTargetView.Reset();
    shaderResourceView.Reset();
    texture.Reset();
    context.threadSafeAccessRenderingStats([&](gfx::RenderingStats& stats) {
        stats.numActiveTextures--;
        stats.memTextures -= static_cast<int>(getDataSize());
    });
}

void Texture2D::create() {
    if (textureDirty) {
        createTexture();
    }
}

void Texture2D::bind(RenderPass& renderPass, int32_t location) {
    assert(!textureDirty);
    if (samplerStateDirty || !samplerState_) {
        samplerState_ = context.getSamplerState(samplerState.filter, samplerState.wrapU, samplerState.wrapV);
        samplerStateDirty = false;
    }
    renderPass.setTexture(static_cast<UINT>(location), shaderResourceView.Get(), samplerState_);
    context.threadSafeAccessRenderingStats([&](gfx::RenderingStats& stats) { stats.numTextureBindings++; });
}

void Texture2D::upload(const void* pixelData, const Size& size_) {
    setSize(size_);
    if (textureDirty) {
        createTexture();
    }
    if (pixelData) {
        uploadSubRegion(pixelData, size, 0, 0);
    }
}

void Texture2D::uploadSubRegion(const void* pixelData, const Size& size_, uint16_t xOffset, uint16_t yOffset) noexcept {
    assert(texture);
    assert(!textureDirty);
    if (!texture) {
        return;
    }

    const D3D11_BOX box{xOffset, yOffset, 0, xOffset + size_.width, yOffset + size_.height, 1};
    const auto rowPitch = static_cast<UINT>(size_.width * getPixelStride());
    context.getDeviceContext()->UpdateSubresource(texture.Get(), 0, &box, pixelData, rowPitch, 0);
    context.threadSafeAccessRenderingStats([&](gfx::RenderingStats& stats) {
        stats.numTextureUpdates++;
        stats.textureUpdateBytes += rowPitch * size_.height;
    });
}

void Texture2D::upload() {
    if (image && image->valid()) {
        setFormat(gfx::TexturePixelType::RGBA, gfx::TextureChannelDataType::UnsignedByte);
        upload(image->data.get(), image->size);
        image.reset();
    }
}

} // namespace d3d11
} // namespace mln
