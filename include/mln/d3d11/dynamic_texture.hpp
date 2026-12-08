#pragma once

#include <mln/gfx/dynamic_texture.hpp>

namespace mln {
namespace d3d11 {

class Context;

class DynamicTexture : public gfx::DynamicTexture {
public:
    DynamicTexture(Context& context, Size size, gfx::TexturePixelType pixelType);

    void uploadImage(const uint8_t* pixelData, gfx::TextureHandle& texHandle) override;
};

} // namespace d3d11
} // namespace mln
