#pragma once

#include <mln/d3d11/renderer_backend.hpp>
#include <mln/gfx/headless_backend.hpp>

#include <memory>

namespace mln {
namespace d3d11 {

class HeadlessBackend final : public d3d11::RendererBackend, public gfx::HeadlessBackend {
public:
    HeadlessBackend(Size = {256, 256},
                    SwapBehaviour = SwapBehaviour::NoFlush,
                    gfx::ContextMode = gfx::ContextMode::Unique);
    ~HeadlessBackend() override;

    gfx::Renderable& getDefaultRenderable() override;
    PremultipliedImage readStillImage() override;
    RendererBackend* getRendererBackend() override;
    SwapBehaviour getSwapBehaviour() const { return swapBehaviour; }

private:
    void activate() override {}
    void deactivate() override {}
    void ensureResource();

    SwapBehaviour swapBehaviour = SwapBehaviour::NoFlush;
};

} // namespace d3d11
} // namespace mln
