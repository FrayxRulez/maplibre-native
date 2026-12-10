#include <mln/qrhi/layer_group.hpp>

#include <mln/qrhi/context.hpp>
#include <mln/qrhi/drawable.hpp>
#include <mln/qrhi/render_pass.hpp>
#include <mln/gfx/drawable_tweaker.hpp>
#include <mln/gfx/upload_pass.hpp>
#include <mln/renderer/paint_parameters.hpp>
#include <mln/renderer/render_tile.hpp>

namespace mln {
namespace qrhi {

namespace {

void uploadDrawables(LayerGroupBase& group, gfx::UploadPass& uploadPass) {
    visitLayerGroupDrawables(group, [&](gfx::Drawable& drawable) {
        if (drawable.getEnabled()) {
            static_cast<Drawable&>(drawable).upload(uploadPass);
        }
    });
}

void renderDrawables(LayerGroupBase& group, const UniformBufferArray& uniformBuffers, PaintParameters& parameters) {
    auto& renderPass = static_cast<RenderPass&>(*parameters.renderPass);

    bool bindUBOs = false;
    visitLayerGroupDrawables(group, [&](gfx::Drawable& drawable) {
        if (!drawable.getEnabled() || !drawable.hasRenderPass(parameters.pass)) {
            return;
        }

        if (!bindUBOs) {
            uniformBuffers.bindQRhi(renderPass);
            bindUBOs = true;
        }

        for (const auto& tweaker : drawable.getTweakers()) {
            tweaker->execute(drawable, parameters);
        }

        drawable.draw(parameters);
    });
}

} // namespace

TileLayerGroup::TileLayerGroup(int32_t layerIndex_, std::size_t initialCapacity, std::string name_)
    : mln::TileLayerGroup(layerIndex_, initialCapacity, std::move(name_)) {}

void TileLayerGroup::upload(gfx::UploadPass& uploadPass) {
    if (!enabled || !getDrawableCount()) {
        return;
    }
    uploadDrawables(*this, uploadPass);

    if (stencilTiles) {
        auto& context = static_cast<Context&>(uploadPass.getContext());
        for (const auto& tile : *stencilTiles) {
            context.addClipTile(tile.get().id, tile.get().matrix);
        }
    }
}

void TileLayerGroup::render(RenderOrchestrator&, PaintParameters& parameters) {
    if (!enabled || !getDrawableCount() || !parameters.renderPass) {
        return;
    }

    if (stencilTiles && !stencilTiles->empty()) {
        parameters.renderTileClippingMasks(stencilTiles);
    }

    renderDrawables(*this, uniformBuffers, parameters);
}

LayerGroup::LayerGroup(int32_t layerIndex_, std::size_t initialCapacity, std::string name_)
    : mln::LayerGroup(layerIndex_, initialCapacity, std::move(name_)) {}

void LayerGroup::upload(gfx::UploadPass& uploadPass) {
    if (!enabled) {
        return;
    }
    uploadDrawables(*this, uploadPass);
}

void LayerGroup::render(RenderOrchestrator&, PaintParameters& parameters) {
    if (!enabled || !getDrawableCount() || !parameters.renderPass) {
        return;
    }

    renderDrawables(*this, uniformBuffers, parameters);
}

} // namespace qrhi
} // namespace mln
