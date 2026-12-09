#include <mln/software/layer_group.hpp>

#include <mln/software/drawable.hpp>
#include <mln/software/render_pass.hpp>
#include <mln/gfx/drawable_tweaker.hpp>
#include <mln/gfx/upload_pass.hpp>
#include <mln/renderer/paint_parameters.hpp>

namespace mln {
namespace software {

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
            uniformBuffers.bindSoftware(renderPass);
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

} // namespace software
} // namespace mln
