#include <mln/d3d11/headless_backend.hpp>

#include <mln/d3d11/context.hpp>
#include <mln/d3d11/renderable_resource.hpp>
#include <mln/gfx/backend_scope.hpp>
#include <mln/gfx/offscreen_texture.hpp>

namespace mln {
namespace d3d11 {

class HeadlessRenderableResource final : public RenderableResource {
public:
    HeadlessRenderableResource(Context& context, Size size)
        : offscreenTexture(context.createOffscreenTexture(size, gfx::TextureChannelDataType::UnsignedByte, true, true)) {}

    void bind() override { target().bind(); }
    void swap() override { target().swap(); }

    ID3D11RenderTargetView* getRenderTargetView() const override { return target().getRenderTargetView(); }
    ID3D11DepthStencilView* getDepthStencilView() const override { return target().getDepthStencilView(); }
    Size getSize() const override { return target().getSize(); }

    PremultipliedImage readStillImage() { return offscreenTexture->readStillImage(); }

private:
    RenderableResource& target() const { return offscreenTexture->getResource<RenderableResource>(); }

    std::unique_ptr<gfx::OffscreenTexture> offscreenTexture;
};

HeadlessBackend::HeadlessBackend(const Size size_, SwapBehaviour swapBehaviour_, const gfx::ContextMode contextMode_)
    : d3d11::RendererBackend(contextMode_),
      gfx::HeadlessBackend(size_),
      swapBehaviour(swapBehaviour_) {}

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
    return getResource<HeadlessRenderableResource>().readStillImage();
}

RendererBackend* HeadlessBackend::getRendererBackend() {
    return this;
}

} // namespace d3d11

namespace gfx {

template <>
std::unique_ptr<gfx::HeadlessBackend> Backend::Create<gfx::Backend::Type::D3D11>(
    const Size size, gfx::HeadlessBackend::SwapBehaviour swapBehavior, const gfx::ContextMode contextMode) {
    return std::make_unique<d3d11::HeadlessBackend>(size, swapBehavior, contextMode);
}

} // namespace gfx
} // namespace mln
