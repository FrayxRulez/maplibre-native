#pragma once

#include <mln/qrhi/uniform_buffer.hpp>
#include <mln/renderer/layer_group.hpp>

namespace mln {

class PaintParameters;

namespace qrhi {

/// A layer group for tile-based drawables
class TileLayerGroup : public mln::TileLayerGroup {
public:
    TileLayerGroup(int32_t layerIndex, std::size_t initialCapacity, std::string name);
    ~TileLayerGroup() override {}

    /// Also hands the context the matrices of the stencil tiles, which the clip masks draw within the pass.
    void upload(gfx::UploadPass&) override;
    void render(RenderOrchestrator&, PaintParameters&) override;

    const gfx::UniformBufferArray& getUniformBuffers() const override { return uniformBuffers; }
    gfx::UniformBufferArray& mutableUniformBuffers() override { return uniformBuffers; }

protected:
    UniformBufferArray uniformBuffers;
};

/// A layer group for non-tile-based drawables
class LayerGroup : public mln::LayerGroup {
public:
    LayerGroup(int32_t layerIndex, std::size_t initialCapacity, std::string name);
    ~LayerGroup() override {}

    void upload(gfx::UploadPass&) override;
    void render(RenderOrchestrator&, PaintParameters&) override;

    const gfx::UniformBufferArray& getUniformBuffers() const override { return uniformBuffers; }
    gfx::UniformBufferArray& mutableUniformBuffers() override { return uniformBuffers; }

protected:
    UniformBufferArray uniformBuffers;
};

} // namespace qrhi
} // namespace mln
