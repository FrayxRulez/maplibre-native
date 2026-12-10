#pragma once

#include <mln/gfx/renderable.hpp>

#include <rhi/qrhi.h>

namespace mln {
namespace qrhi {

class RenderableResource : public gfx::RenderableResource {
protected:
    explicit RenderableResource() = default;

public:
    /// Called once the frame is encoded, outside any pass, with a batch submitted before the frame ends.
    virtual void swap(QRhiResourceUpdateBatch&) {}

    /// Null until `bind()` created the target, and when that failed.
    virtual QRhiRenderTarget* getRenderTarget() const = 0;
};

} // namespace qrhi
} // namespace mln
