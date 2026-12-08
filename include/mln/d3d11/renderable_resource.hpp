#pragma once

#include <mln/d3d11/d3d11.hpp>
#include <mln/gfx/renderable.hpp>
#include <mln/util/size.hpp>

namespace mln {
namespace d3d11 {

class RendererBackend;

class RenderableResource : public gfx::RenderableResource {
protected:
    explicit RenderableResource() = default;

public:
    /// Called once the frame is encoded: presents a swap chain, or does nothing for a texture.
    virtual void swap() {}

    virtual ID3D11RenderTargetView* getRenderTargetView() const = 0;

    /// Null when the target has no depth-stencil attachment.
    virtual ID3D11DepthStencilView* getDepthStencilView() const = 0;

    virtual Size getSize() const = 0;
};

} // namespace d3d11
} // namespace mln
