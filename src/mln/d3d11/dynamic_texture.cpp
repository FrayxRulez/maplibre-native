#include <mln/d3d11/dynamic_texture.hpp>

#include <mln/d3d11/context.hpp>
#include <mln/d3d11/texture2d.hpp>

namespace mln {
namespace d3d11 {

DynamicTexture::DynamicTexture(Context& context, Size size, gfx::TexturePixelType pixelType)
    : gfx::DynamicTexture(context, size, pixelType) {}

void DynamicTexture::uploadImage(const uint8_t* pixelData, gfx::TextureHandle& texHandle) {
    std::scoped_lock lock(mutex);
    const auto& rect = texHandle.getRectangle();
    const auto imageSize = Size(rect.w, rect.h);

    texture->create();
    texture->uploadSubRegion(pixelData, imageSize, rect.x, rect.y);

    gfx::DynamicTexture::uploadImage(pixelData, texHandle);
}

} // namespace d3d11
} // namespace mln
