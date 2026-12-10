#pragma once

#include <mln/gfx/texture2d.hpp>
#include <mln/util/image.hpp>
#include <mln/util/size.hpp>

#include <rhi/qrhi.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace mln {
namespace qrhi {

class Context;

/// Workers may construct the texture and set its state; the render thread creates and writes the GPU texture.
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

    void setRenderTarget(bool value) noexcept;

    /// Sub-region uploads from `startBatch` to `submitBatch` reach the texture as one upload, in their order.
    void startBatch() noexcept;
    void submitBatch();

    const SamplerState& getSamplerState() const noexcept { return samplerState; }

    /// Null until the render thread created the texture, and when that failed.
    QRhiTexture* getRhiTexture() const noexcept { return texture; }

private:
    QRhiTexture::Format getRhiFormat() const noexcept;
    void createTexture(bool clear);
    void destroyTexture() noexcept;
    QRhiTextureUploadEntry uploadEntry(QByteArray data, const Size& size, uint16_t xOffset, uint16_t yOffset) const;
    void queueUpload(const QRhiTextureUploadDescription&);

    Context& context;
    QRhiTexture* texture = nullptr;

    Size size{0, 0};
    gfx::TexturePixelType pixelFormat{gfx::TexturePixelType::RGBA};
    gfx::TextureChannelDataType channelType{gfx::TextureChannelDataType::UnsignedByte};
    SamplerState samplerState{};
    std::shared_ptr<PremultipliedImage> image;
    std::vector<QRhiTextureUploadEntry> batch;
    bool batching = false;
    bool renderTarget = false;
};

} // namespace qrhi
} // namespace mln
