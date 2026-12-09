#pragma once

#include <mln/gfx/dynamic_texture.hpp>

#include <memory>
#include <unordered_map>

namespace mln {

namespace gfx {
class Context;
} // namespace gfx

namespace software {

/// A dynamic atlas texture with the GL backend's deferred upload: workers hand over owned copies of their images, and
/// the render thread copies them into the texture storage in `uploadDeferredImages`, before any draw samples it. No
/// worker writes into storage the render thread reads.
class DynamicTexture : public gfx::DynamicTexture {
public:
    DynamicTexture(gfx::Context& context, Size size, gfx::TexturePixelType pixelType);

    void uploadImage(const uint8_t* pixelData, gfx::TextureHandle& texHandle) override;
    void uploadDeferredImages(gfx::UploadPass&) override;
    bool removeTexture(const gfx::TextureHandle& texHandle) override;

    using ImagesToUpload =
        std::unordered_map<gfx::TextureHandle, std::unique_ptr<uint8_t[]>, gfx::TextureHandle::Hasher>;

private:
    bool deferredCreation = true;
    ImagesToUpload imagesToUpload;
};

} // namespace software
} // namespace mln
