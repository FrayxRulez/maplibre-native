#pragma once

#include <mln/gfx/renderable.hpp>
#include <mln/software/rasterizer.hpp>
#include <mln/util/size.hpp>

namespace mln {
namespace software {

class RenderableResource : public gfx::RenderableResource {
protected:
    explicit RenderableResource() = default;

public:
    /// Called once the frame is encoded; a CPU target has nothing to present.
    virtual void swap() {}

    /// The storage the passes draw into, allocated by `bind()`. The view stays valid until the resource is destroyed;
    /// it is empty when the target has no storage.
    virtual Framebuffer getFramebuffer() = 0;

    virtual Size getSize() const = 0;
};

} // namespace software
} // namespace mln
