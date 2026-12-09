#include <mln/software/dynamic_texture.hpp>

#include <mln/gfx/texture2d.hpp>

#include <algorithm>
#include <cstddef>

namespace mln {
namespace software {

DynamicTexture::DynamicTexture(gfx::Context& context, Size size, gfx::TexturePixelType pixelType)
    : gfx::DynamicTexture(context, size, pixelType) {}

void DynamicTexture::uploadImage(const uint8_t* pixelData, gfx::TextureHandle& texHandle) {
    std::scoped_lock lock(mutex);
    const auto& rect = texHandle.getRectangle();

    const auto size = static_cast<std::size_t>(rect.w) * rect.h * texture->getPixelStride();
    auto imageData = std::make_unique<uint8_t[]>(size);
    if (pixelData) {
        std::copy(pixelData, pixelData + size, imageData.get());
    }
    imagesToUpload.emplace(texHandle, std::move(imageData));

    gfx::DynamicTexture::uploadImage(pixelData, texHandle);
}

void DynamicTexture::uploadDeferredImages(gfx::UploadPass&) {
    std::scoped_lock lock(mutex);
    if (deferredCreation) {
        texture->create();
        deferredCreation = false;
    }
    for (const auto& pair : imagesToUpload) {
        const auto& rect = pair.first.getRectangle();
        texture->uploadSubRegion(pair.second.get(), Size(rect.w, rect.h), rect.x, rect.y);
    }
    imagesToUpload.clear();
}

bool DynamicTexture::removeTexture(const gfx::TextureHandle& texHandle) {
    if (gfx::DynamicTexture::removeTexture(texHandle)) {
        std::scoped_lock lock(mutex);
        imagesToUpload.erase(texHandle);
        return true;
    }
    return false;
}

} // namespace software
} // namespace mln
