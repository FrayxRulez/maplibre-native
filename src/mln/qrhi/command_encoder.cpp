#include <mln/qrhi/command_encoder.hpp>

#include <mln/qrhi/context.hpp>
#include <mln/qrhi/render_pass.hpp>
#include <mln/qrhi/renderable_resource.hpp>
#include <mln/qrhi/renderer_backend.hpp>
#include <mln/qrhi/upload_pass.hpp>

namespace mln {
namespace qrhi {

std::unique_ptr<gfx::UploadPass> CommandEncoder::createUploadPass(const char* name, gfx::Renderable& renderable) {
    return std::make_unique<UploadPass>(renderable, *this, name);
}

std::unique_ptr<gfx::RenderPass> CommandEncoder::createRenderPass(const char* name,
                                                                  const gfx::RenderPassDescriptor& descriptor) {
    return std::make_unique<RenderPass>(*this, name, descriptor);
}

void CommandEncoder::present(gfx::Renderable& renderable) {
    auto* commandBuffer = context.getCommandBuffer();
    if (!commandBuffer) {
        return;
    }
    auto* batch = context.getBackend().getRhi().nextResourceUpdateBatch();
    if (!batch) {
        context.getBackend().fail("no resource update batch for the readback");
        return;
    }
    renderable.getResource<RenderableResource>().swap(*batch);
    commandBuffer->resourceUpdate(batch);
}

} // namespace qrhi
} // namespace mln
