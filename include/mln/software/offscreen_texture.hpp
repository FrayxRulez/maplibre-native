#pragma once

#include <mln/gfx/offscreen_texture.hpp>
#include <mln/gfx/types.hpp>

namespace mln {
namespace software {

class Context;

/// A render target: an RGBA texture holding premultiplied 8-bit color, with depth and stencil buffers of the same size
/// when requested.
class OffscreenTexture final : public gfx::OffscreenTexture {
public:
    OffscreenTexture(Context&, Size size, bool depth, bool stencil);

    bool isRenderable() override { return true; }

    /// A copy of the color, which the next clear or resize of the target doesn't touch.
    PremultipliedImage readStillImage() override;

    const gfx::Texture2DPtr& getTexture() override;
};

} // namespace software
} // namespace mln
