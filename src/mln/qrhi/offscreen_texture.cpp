#include <mln/qrhi/offscreen_texture.hpp>

#include <mln/qrhi/context.hpp>
#include <mln/qrhi/renderable_resource.hpp>
#include <mln/qrhi/renderer_backend.hpp>
#include <mln/qrhi/texture2d.hpp>

#include <cstring>
#include <utility>

namespace mln {
namespace qrhi {

class OffscreenTextureResource final : public RenderableResource {
public:
    OffscreenTextureResource(Context& context_, const Size size_, bool depth, bool stencil)
        : context(context_),
          size(size_),
          depthStencil(depth || stencil) {
        colorTexture = context.createTexture2D();
        colorTexture->setSize(size);
        colorTexture->setFormat(gfx::TexturePixelType::RGBA, gfx::TextureChannelDataType::UnsignedByte);
        colorTexture->setSamplerConfiguration({.filter = gfx::TextureFilterType::Linear,
                                               .wrapU = gfx::TextureWrapType::Clamp,
                                               .wrapV = gfx::TextureWrapType::Clamp});
        texture().setRenderTarget(true);

        context.renderingStats().numFrameBuffers++;
    }

    ~OffscreenTextureResource() noexcept override {
        if (readbackInFlight) {
            context.getBackend().getRhi().finish();
        }
        context.releaseLater(target);
        context.releaseLater(descriptor);
        context.releaseLater(depthStencilBuffer);
        context.renderingStats().numFrameBuffers--;
    }

    void bind() override {
        if (target || context.getBackend().getFailure()) {
            return;
        }
        texture().create();
        auto* color = texture().getRhiTexture();
        if (!color) {
            return;
        }
        auto& rhi = context.getBackend().getRhi();
        const auto pixelSize = QSize(static_cast<int>(size.width), static_cast<int>(size.height));
        if (depthStencil && !depthStencilBuffer) {
            auto* buffer = rhi.newRenderBuffer(QRhiRenderBuffer::DepthStencil, pixelSize);
            if (!buffer->create()) {
                context.releaseLater(buffer);
                context.getBackend().fail("the depth-stencil buffer couldn't be created");
                return;
            }
            depthStencilBuffer = buffer;
        }

        QRhiTextureRenderTargetDescription description{QRhiColorAttachment(color)};
        description.setDepthStencilBuffer(depthStencilBuffer);
        auto* created = rhi.newTextureRenderTarget(description);
        auto* createdDescriptor = created->newCompatibleRenderPassDescriptor();
        created->setRenderPassDescriptor(createdDescriptor);
        if (!createdDescriptor || !created->create()) {
            context.releaseLater(created);
            context.releaseLater(createdDescriptor);
            context.getBackend().fail("the render target couldn't be created");
            return;
        }
        target = created;
        descriptor = createdDescriptor;
    }

    QRhiRenderTarget* getRenderTarget() const override { return target; }

    void swap(QRhiResourceUpdateBatch& batch) override {
        if (!target) {
            return;
        }
        readback = {};
        readback.completed = [this] {
            readbackInFlight = false;
        };
        readbackInFlight = true;
        readbackQueued = true;
        batch.readBackTexture(QRhiReadbackDescription(texture().getRhiTexture()), &readback);
    }

    PremultipliedImage readStillImage() {
        auto& backend = context.getBackend();
        if (!readbackQueued || backend.getFailure()) {
            return {};
        }
        const auto rowBytes = static_cast<std::size_t>(size.width) * 4;
        const auto bytes = rowBytes * size.height;
        if (readbackInFlight || readback.format != QRhiTexture::RGBA8 ||
            readback.pixelSize != QSize(static_cast<int>(size.width), static_cast<int>(size.height)) ||
            static_cast<std::size_t>(readback.data.size()) != bytes) {
            backend.fail("the frame readback failed");
            return {};
        }
        const auto* source = reinterpret_cast<const uint8_t*>(readback.data.constData());
        if (!backend.getRhi().isYUpInFramebuffer()) {
            return {size, source, bytes};
        }
        PremultipliedImage image(size);
        for (uint32_t row = 0; row < size.height; ++row) {
            std::memcpy(image.data.get() + row * rowBytes, source + (size.height - 1 - row) * rowBytes, rowBytes);
        }
        return image;
    }

    gfx::Texture2DPtr& getTexture() { return colorTexture; }

private:
    Texture2D& texture() const { return static_cast<Texture2D&>(*colorTexture); }

    Context& context;
    const Size size;
    const bool depthStencil;
    gfx::Texture2DPtr colorTexture;
    QRhiRenderBuffer* depthStencilBuffer = nullptr;
    QRhiRenderPassDescriptor* descriptor = nullptr;
    QRhiTextureRenderTarget* target = nullptr;

    // Written by QRhi until the frame that queued the readback has completed.
    QRhiReadbackResult readback{};
    bool readbackInFlight = false;
    bool readbackQueued = false;
};

OffscreenTexture::OffscreenTexture(Context& context, const Size size_, bool depth, bool stencil)
    : gfx::OffscreenTexture(size_, std::make_unique<OffscreenTextureResource>(context, size_, depth, stencil)) {}

PremultipliedImage OffscreenTexture::readStillImage() {
    return getResource<OffscreenTextureResource>().readStillImage();
}

const gfx::Texture2DPtr& OffscreenTexture::getTexture() {
    return getResource<OffscreenTextureResource>().getTexture();
}

} // namespace qrhi
} // namespace mln
