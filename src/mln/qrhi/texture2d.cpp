#include <mln/qrhi/texture2d.hpp>

#include <mln/qrhi/context.hpp>
#include <mln/qrhi/renderer_backend.hpp>

#include <string>
#include <utility>

namespace mln {
namespace qrhi {

Texture2D::Texture2D(Context& context_)
    : context(context_) {}

Texture2D::~Texture2D() {
    destroyTexture();
}

gfx::Texture2D& Texture2D::setSamplerConfiguration(const SamplerState& samplerState_) noexcept {
    samplerState = samplerState_;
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
    return *this;
}

gfx::Texture2D& Texture2D::setSize(Size size_) noexcept {
    if (size_ == size) {
        return *this;
    }
    destroyTexture();
    size = size_;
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
    }
}

size_t Texture2D::getDataSize() const noexcept {
    return static_cast<size_t>(size.width) * size.height *
           getPixelStride(); // NOLINT(clang-analyzer-optin.cplusplus.VirtualCall)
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
        case gfx::TexturePixelType::Luminance:
            return 1;
    }
    return 0;
}

QRhiTexture::Format Texture2D::getRhiFormat() const noexcept {
    if (channelType == gfx::TextureChannelDataType::UnsignedByte) {
        switch (pixelFormat) {
            case gfx::TexturePixelType::RGBA:
                return QRhiTexture::RGBA8;
            case gfx::TexturePixelType::Alpha:
                return QRhiTexture::R8;
            default:
                break;
        }
    }
    return QRhiTexture::UnknownFormat;
}

void Texture2D::create() {
    if (!texture) {
        createTexture(/*clear=*/!renderTarget);
    }
}

void Texture2D::createTexture(bool clear) {
    if (size.isEmpty()) {
        return;
    }
    auto& backend = context.getBackend();
    const auto format = getRhiFormat();
    if (format == QRhiTexture::UnknownFormat) {
        backend.fail("a texture has an unsupported format");
        return;
    }
    QRhiTexture::Flags flags;
    if (renderTarget) {
        flags |= QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource;
    }
    auto* created = backend.getRhi().newTexture(
        format, QSize(static_cast<int>(size.width), static_cast<int>(size.height)), 1, flags);
    if (!created->create()) {
        context.releaseLater(created);
        backend.fail("a texture of " + std::to_string(size.width) + "x" + std::to_string(size.height) +
                     " couldn't be created");
        return;
    }
    texture = created;

    context.threadSafeAccessRenderingStats([&](gfx::RenderingStats& stats) {
        stats.numCreatedTextures++;
        stats.numActiveTextures++;
        stats.memTextures += static_cast<int>(getDataSize());
    });

    if (clear) {
        queueUpload(uploadEntry(QByteArray(static_cast<qsizetype>(getDataSize()), '\0'), size, 0, 0));
    }
}

void Texture2D::destroyTexture() noexcept {
    if (!texture) {
        return;
    }
    context.releaseLater(std::exchange(texture, nullptr));
    context.threadSafeAccessRenderingStats([&](gfx::RenderingStats& stats) {
        stats.numActiveTextures--;
        stats.memTextures -= static_cast<int>(getDataSize());
    });
}

void Texture2D::upload(const void* pixelData, const Size& size_) {
    setSize(size_);
    if (!texture) {
        // Data for the whole texture replaces the zeros a new texture would get.
        createTexture(/*clear=*/!renderTarget && !pixelData);
    }
    if (pixelData) {
        uploadSubRegion(pixelData, size, 0, 0);
    }
}

void Texture2D::uploadSubRegion(const void* pixelData, const Size& size_, uint16_t xOffset, uint16_t yOffset) noexcept {
    if (!pixelData || size_.isEmpty() || !texture) {
        return;
    }
    if (static_cast<uint64_t>(xOffset) + size_.width > size.width ||
        static_cast<uint64_t>(yOffset) + size_.height > size.height) {
        return;
    }
    const auto bytes = static_cast<size_t>(size_.width) * size_.height * getPixelStride();
    auto entry = uploadEntry(
        QByteArray(static_cast<const char*>(pixelData), static_cast<qsizetype>(bytes)), size_, xOffset, yOffset);
    if (batching) {
        batch.push_back(std::move(entry));
    } else {
        queueUpload(std::move(entry));
    }
}

void Texture2D::startBatch() noexcept {
    batching = true;
}

void Texture2D::submitBatch() {
    batching = false;
    if (batch.empty()) {
        return;
    }
    QRhiTextureUploadDescription description;
    description.setEntries(batch.cbegin(), batch.cend());
    batch.clear();
    queueUpload(description);
}

QRhiTextureUploadEntry Texture2D::uploadEntry(QByteArray data,
                                              const Size& size_,
                                              uint16_t xOffset,
                                              uint16_t yOffset) const {
    QRhiTextureSubresourceUploadDescription description(std::move(data));
    description.setDataStride(static_cast<quint32>(size_.width * getPixelStride()));
    description.setSourceSize(QSize(static_cast<int>(size_.width), static_cast<int>(size_.height)));
    description.setDestinationTopLeft(QPoint(xOffset, yOffset));
    return QRhiTextureUploadEntry(0, 0, description);
}

void Texture2D::queueUpload(const QRhiTextureUploadDescription& description) {
    auto* updates = context.getResourceUpdates();
    if (!updates) {
        return;
    }
    updates->uploadTexture(texture, description);

    context.threadSafeAccessRenderingStats([&](gfx::RenderingStats& stats) {
        for (auto entry = description.cbeginEntries(); entry != description.cendEntries(); ++entry) {
            stats.numTextureUpdates++;
            stats.textureUpdateBytes += static_cast<std::size_t>(entry->description().data().size());
        }
    });
}

void Texture2D::upload() {
    if (image && image->valid()) {
        setFormat(gfx::TexturePixelType::RGBA, gfx::TextureChannelDataType::UnsignedByte);
        upload(image->data.get(), image->size);
        image.reset();
    }
}

} // namespace qrhi
} // namespace mln
