#include <mln/software/headless_backend.hpp>

#include <mln/software/context.hpp>
#include <mln/software/renderable_resource.hpp>
#include <mln/gfx/backend_scope.hpp>
#include <mln/gfx/offscreen_texture.hpp>

namespace mln {
namespace software {

class HeadlessRenderableResource final : public RenderableResource {
public:
    HeadlessRenderableResource(Context& context, Size size)
        : offscreenTexture(context.createOffscreenTexture(size, gfx::TextureChannelDataType::UnsignedByte, true, true)) {}

    void bind() override { target().bind(); }
    void swap() override { target().swap(); }

    Framebuffer getFramebuffer() override { return target().getFramebuffer(); }
    Size getSize() const override { return target().getSize(); }

    PremultipliedImage readStillImage() { return offscreenTexture->readStillImage(); }

private:
    RenderableResource& target() const { return offscreenTexture->getResource<RenderableResource>(); }

    std::unique_ptr<gfx::OffscreenTexture> offscreenTexture;
};

HeadlessBackend::HeadlessBackend(const Size size_, SwapBehaviour, const gfx::ContextMode contextMode_)
    : software::RendererBackend(contextMode_),
      gfx::HeadlessBackend(size_) {}

HeadlessBackend::~HeadlessBackend() {
    gfx::BackendScope guard{*this, gfx::BackendScope::ScopeType::Implicit};
    resource.reset();
    context.reset();
}

gfx::Renderable& HeadlessBackend::getDefaultRenderable() {
    ensureResource();
    return *this;
}

void HeadlessBackend::ensureResource() {
    if (!resource) {
        resource = std::make_unique<HeadlessRenderableResource>(static_cast<Context&>(getContext()), getSize());
    }
}

PremultipliedImage HeadlessBackend::readStillImage() {
    return resource ? getResource<HeadlessRenderableResource>().readStillImage() : PremultipliedImage{};
}

gfx::RendererBackend* HeadlessBackend::getRendererBackend() {
    return this;
}

} // namespace software

namespace gfx {

template <>
std::unique_ptr<gfx::HeadlessBackend> Backend::Create<gfx::Backend::Type::Software>(
    const Size size, gfx::HeadlessBackend::SwapBehaviour swapBehavior, const gfx::ContextMode contextMode) {
    return std::make_unique<software::HeadlessBackend>(size, swapBehavior, contextMode);
}

} // namespace gfx
} // namespace mln
