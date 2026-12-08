#pragma once

#include <mln/gfx/command_encoder.hpp>

#include <memory>

namespace mln {
namespace gfx {
class Renderable;
} // namespace gfx

namespace d3d11 {

class Context;

class CommandEncoder final : public gfx::CommandEncoder {
public:
    explicit CommandEncoder(Context& context_)
        : context(context_) {}
    ~CommandEncoder() override = default;

    Context& getContext() { return context; }

    std::unique_ptr<gfx::UploadPass> createUploadPass(const char* name, gfx::Renderable&) override;
    std::unique_ptr<gfx::RenderPass> createRenderPass(const char* name, const gfx::RenderPassDescriptor&) override;
    void present(gfx::Renderable&) override;

private:
    void pushDebugGroup(const char* name) override;
    void popDebugGroup() override;

    Context& context;
};

} // namespace d3d11
} // namespace mln
