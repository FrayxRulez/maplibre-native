#include <mln/software/command_encoder.hpp>

#include <mln/software/context.hpp>
#include <mln/software/render_pass.hpp>
#include <mln/software/renderable_resource.hpp>
#include <mln/software/upload_pass.hpp>

namespace mln {
namespace software {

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

} // namespace software
} // namespace mln
