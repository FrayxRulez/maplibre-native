#pragma once

#include <mln/gfx/offscreen_texture.hpp>
#include <mln/gfx/types.hpp>

namespace mln {
namespace qrhi {

class Context;

class OffscreenTexture final : public gfx::OffscreenTexture {
public:
    OffscreenTexture(Context&, Size size, bool depth, bool stencil);

    bool isRenderable() override { return true; }

    /// The color read back by the last presented frame; empty before one, and when the readback failed.
    PremultipliedImage readStillImage() override;

    const gfx::Texture2DPtr& getTexture() override;
};

} // namespace qrhi
} // namespace mln
