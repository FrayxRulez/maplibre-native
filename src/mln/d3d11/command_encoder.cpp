#include <mln/d3d11/command_encoder.hpp>

#include <mln/d3d11/context.hpp>
#include <mln/d3d11/render_pass.hpp>
#include <mln/d3d11/renderable_resource.hpp>
#include <mln/d3d11/upload_pass.hpp>

namespace mln {
namespace d3d11 {

std::unique_ptr<gfx::UploadPass> CommandEncoder::createUploadPass(const char* name, gfx::Renderable& renderable) {
    return std::make_unique<UploadPass>(renderable, *this, name);
}

std::unique_ptr<gfx::RenderPass> CommandEncoder::createRenderPass(const char* name,
                                                                  const gfx::RenderPassDescriptor& descriptor) {
    return std::make_unique<RenderPass>(*this, name, descriptor);
}

void CommandEncoder::present(gfx::Renderable& renderable) {
    renderable.getResource<RenderableResource>().swap();
}

void CommandEncoder::pushDebugGroup(const char*) {}

void CommandEncoder::popDebugGroup() {}

} // namespace d3d11
} // namespace mln
