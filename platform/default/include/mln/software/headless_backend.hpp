#pragma once

#include <mln/software/renderer_backend.hpp>
#include <mln/gfx/headless_backend.hpp>

#include <memory>

namespace mln {
namespace software {

/// Renders into an offscreen target with depth and stencil, created on first use and recreated after a resize.
class HeadlessBackend final : public software::RendererBackend, public gfx::HeadlessBackend {
public:
    HeadlessBackend(Size = {256, 256},
                    SwapBehaviour = SwapBehaviour::NoFlush,
                    gfx::ContextMode = gfx::ContextMode::Unique);
    ~HeadlessBackend() override;

    gfx::Renderable& getDefaultRenderable() override;

    /// A copy of the last frame; empty when no frame was drawn at the current size.
    PremultipliedImage readStillImage() override;
    gfx::RendererBackend* getRendererBackend() override;

private:
    void activate() override {}
    void deactivate() override {}
    void ensureResource();
};

} // namespace software
} // namespace mln
