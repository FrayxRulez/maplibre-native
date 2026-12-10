#include <mln/d3d11/layer_group.hpp>

#include <mln/d3d11/context.hpp>
#include <mln/d3d11/drawable.hpp>
#include <mln/d3d11/render_pass.hpp>
#include <mln/gfx/drawable_tweaker.hpp>
#include <mln/gfx/upload_pass.hpp>
#include <mln/renderer/paint_parameters.hpp>

namespace mln {
namespace d3d11 {

TileLayerGroup::TileLayerGroup(int32_t layerIndex_, std::size_t initialCapacity, std::string name_)
    : mln::TileLayerGroup(layerIndex_, initialCapacity, std::move(name_)) {}

void TileLayerGroup::upload(gfx::UploadPass& uploadPass) {
    if (!enabled || !getDrawableCount()) {
        return;
    }
    visitDrawables([&](gfx::Drawable& drawable) {
        if (drawable.getEnabled()) {
            static_cast<Drawable&>(drawable).upload(uploadPass);
        }
    });
}

void TileLayerGroup::render(RenderOrchestrator&, PaintParameters& parameters) {
    if (!enabled || !getDrawableCount() || !parameters.renderPass) {
        return;
    }

    auto& context = static_cast<Context&>(parameters.context);
    auto& renderPass = static_cast<RenderPass&>(*parameters.renderPass);

    // `stencilModeFor3D` hands out a new value on every call, so a group with 3D features takes one for all of
    // them. 2D and 3D features in one group are not supported.
    bool features3d = false;
    bool stencil3d = false;
    gfx::StencilMode stencilMode3d;

    visitDrawables([&](const gfx::Drawable& drawable) {
        if (drawable.getEnabled() && drawable.getIs3D() && drawable.hasRenderPass(parameters.pass)) {
            features3d = true;
            if (drawable.getEnableStencil()) {
                stencil3d = true;
            }
        }
    });

    if (features3d) {
        if (stencil3d) {
            stencilMode3d = parameters.stencilModeFor3D();
        }
    } else if (stencilTiles && !stencilTiles->empty()) {
        parameters.renderTileClippingMasks(stencilTiles);
    }

    bool bindUBOs = false;
    visitDrawables([&](gfx::Drawable& drawable) {
        if (!drawable.getEnabled() || !drawable.hasRenderPass(parameters.pass)) {
            return;
        }

        if (!bindUBOs) {
            uniformBuffers.bindD3D11(renderPass);
            bindUBOs = true;
        }

        for (const auto& tweaker : drawable.getTweakers()) {
            tweaker->execute(drawable, parameters);
        }

        // 2D drawables set their own depth-stencil state in `draw`.
        if (features3d) {
            const auto depthMode = drawable.getEnableDepth() ? parameters.depthModeFor3D(drawable.getDepthType())
                                                             : gfx::DepthMode::disabled();
            const auto stencilMode = drawable.getEnableStencil() ? stencilMode3d : gfx::StencilMode::disabled();
            renderPass.setDepthStencilState(context.getDepthStencilState(depthMode, stencilMode),
                                            static_cast<UINT>(stencilMode.ref));
        }

        drawable.draw(parameters);
    });
}

LayerGroup::LayerGroup(int32_t layerIndex_, std::size_t initialCapacity, std::string name_)
    : mln::LayerGroup(layerIndex_, initialCapacity, std::move(name_)) {}

void LayerGroup::upload(gfx::UploadPass& uploadPass) {
    if (!enabled) {
        return;
    }
    visitDrawables([&](gfx::Drawable& drawable) {
        if (drawable.getEnabled()) {
            static_cast<Drawable&>(drawable).upload(uploadPass);
        }
    });
}

void LayerGroup::render(RenderOrchestrator&, PaintParameters& parameters) {
    if (!enabled || !getDrawableCount() || !parameters.renderPass) {
        return;
    }

    auto& context = static_cast<Context&>(parameters.context);
    auto& renderPass = static_cast<RenderPass&>(*parameters.renderPass);

    bool bindUBOs = false;
    visitDrawables([&](gfx::Drawable& drawable) {
        if (!drawable.getEnabled() || !drawable.hasRenderPass(parameters.pass)) {
            return;
        }

        if (!bindUBOs) {
            uniformBuffers.bindD3D11(renderPass);
            bindUBOs = true;
        }

        for (const auto& tweaker : drawable.getTweakers()) {
            tweaker->execute(drawable, parameters);
        }

        // 2D drawables set their own depth-stencil state in `draw`.
        if (drawable.getIs3D()) {
            const auto depthMode = drawable.getEnableDepth() ? parameters.depthModeFor3D(drawable.getDepthType())
                                                             : gfx::DepthMode::disabled();
            renderPass.setDepthStencilState(context.getDepthStencilState(depthMode, gfx::StencilMode::disabled()), 0);
        }

        drawable.draw(parameters);
    });
}

} // namespace d3d11
} // namespace mln
