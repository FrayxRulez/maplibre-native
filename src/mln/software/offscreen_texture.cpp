#include <mln/software/offscreen_texture.hpp>

#include <mln/software/context.hpp>
#include <mln/software/renderable_resource.hpp>
#include <mln/software/texture2d.hpp>

#include <cassert>
#include <vector>

namespace mln {
namespace software {

class OffscreenTextureResource final : public RenderableResource {
public:
    OffscreenTextureResource(Context& context_, const Size size_, bool depth, bool stencil)
        : context(context_),
          size(size_) {
        assert(!size.isEmpty());
        colorTexture = context.createTexture2D();
        colorTexture->setSize(size);
        colorTexture->setFormat(gfx::TexturePixelType::RGBA, gfx::TextureChannelDataType::UnsignedByte);
        colorTexture->setSamplerConfiguration({.filter = gfx::TextureFilterType::Linear,
                                               .wrapU = gfx::TextureWrapType::Clamp,
                                               .wrapV = gfx::TextureWrapType::Clamp});

        const auto pixels = checkedByteCount(size, 1);
        depthBuffer.assign(depth ? pixels : 0, 1.0f);
        stencilBuffer.assign(stencil ? pixels : 0, 0);

        context.renderingStats().numFrameBuffers++;
    }

    ~OffscreenTextureResource() noexcept override { context.renderingStats().numFrameBuffers--; }

    void bind() override { colorTexture->create(); }

    Framebuffer getFramebuffer() override {
        const auto color = texture().getStorage();
        if (color.empty() || color.size() != checkedByteCount(size, 4)) {
            return {};
        }
        return {.size = size,
                .color = color.data(),
                .depth = depthBuffer.empty() ? nullptr : depthBuffer.data(),
                .stencil = stencilBuffer.empty() ? nullptr : stencilBuffer.data()};
    }

    Size getSize() const override { return size; }

    PremultipliedImage readStillImage() {
        const auto color = texture().getStorage();
        if (color.empty() || color.size() != checkedByteCount(size, 4)) {
            return {};
        }
        return {size, color.data(), color.size()};
    }

    gfx::Texture2DPtr& getTexture() {
        assert(colorTexture);
        return colorTexture;
    }

private:
    Texture2D& texture() const { return static_cast<Texture2D&>(*colorTexture); }

    Context& context;
    const Size size;
    gfx::Texture2DPtr colorTexture;
    std::vector<float> depthBuffer;
    std::vector<uint8_t> stencilBuffer;
};

OffscreenTexture::OffscreenTexture(Context& context, const Size size_, bool depth, bool stencil)
    : gfx::OffscreenTexture(size_, std::make_unique<OffscreenTextureResource>(context, size_, depth, stencil)) {}

PremultipliedImage OffscreenTexture::readStillImage() {
    return getResource<OffscreenTextureResource>().readStillImage();
}

const gfx::Texture2DPtr& OffscreenTexture::getTexture() {
    return getResource<OffscreenTextureResource>().getTexture();
}

} // namespace software
} // namespace mln
