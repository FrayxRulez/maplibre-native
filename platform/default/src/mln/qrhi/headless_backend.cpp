#include <mln/qrhi/headless_backend.hpp>

#include <mln/qrhi/context.hpp>
#include <mln/qrhi/renderable_resource.hpp>
#include <mln/gfx/backend_scope.hpp>
#include <mln/gfx/offscreen_texture.hpp>
#include <mln/util/logging.hpp>

#if defined(Q_OS_MACOS)
#include <QtCore/private/qcore_mac_p.h>
#elif !defined(Q_OS_WIN)
#if QT_CONFIG(vulkan) && __has_include(<vulkan/vulkan.h>)
#define MLN_QRHI_VULKAN
#include <QtCore/QVersionNumber>
#include <QtGui/QVulkanInstance>
#endif
#if QT_CONFIG(opengl)
#define MLN_QRHI_OPENGL
#include <QtCore/QThread>
#include <QtGui/QOffscreenSurface>
#include <QtGui/QOpenGLContext>
#include <QtGui/QOpenGLFunctions>
#include <QtGui/QSurfaceFormat>
#endif
#endif

namespace mln {
namespace qrhi {

namespace {

class PlatformDeviceSetup final : public DeviceSetup {
public:
    bool hasSurface() const override {
#ifdef MLN_QRHI_OPENGL
        return fallbackSurface != nullptr;
#else
        return false;
#endif
    }

    QOpenGLContext* lentContext() const {
#ifdef MLN_QRHI_OPENGL
        return glContext.get();
#else
        return nullptr;
#endif
    }

    QRhi::Flags flags;
#ifdef MLN_QRHI_VULKAN
    std::unique_ptr<QVulkanInstance> vulkanInstance;
#endif
#ifdef MLN_QRHI_OPENGL
    std::unique_ptr<QOffscreenSurface> fallbackSurface;
    std::unique_ptr<QOpenGLContext> glContext;
#endif
};

void returnContext([[maybe_unused]] QOpenGLContext* context) {
#ifdef MLN_QRHI_OPENGL
    if (context) {
        context->doneCurrent();
        context->moveToThread(nullptr);
    }
#endif
}

std::unique_ptr<QRhi> createRhi([[maybe_unused]] const PlatformDeviceSetup& setup) {
#if defined(Q_OS_MACOS)
    QRhiMetalInitParams params;
    return std::unique_ptr<QRhi>(QRhi::create(QRhi::Metal, &params, setup.flags));
#elif defined(Q_OS_WIN)
    QRhiD3D11InitParams params;
    return std::unique_ptr<QRhi>(QRhi::create(QRhi::D3D11, &params, setup.flags));
#else
#ifdef MLN_QRHI_VULKAN
    if (setup.vulkanInstance) {
        QRhiVulkanInitParams params;
        params.inst = setup.vulkanInstance.get();
        return std::unique_ptr<QRhi>(QRhi::create(QRhi::Vulkan, &params, setup.flags));
    }
#endif
#ifdef MLN_QRHI_OPENGL
    if (setup.glContext) {
        setup.glContext->moveToThread(QThread::currentThread());
        QRhiGles2InitParams params;
        params.fallbackSurface = setup.fallbackSurface.get();
        QRhiGles2NativeHandles imported;
        imported.context = setup.glContext.get();
        auto rhi = std::unique_ptr<QRhi>(QRhi::create(QRhi::OpenGLES2, &params, setup.flags, &imported));
        // A previous device may have left arrays of the default vertex array object enabled.
        if (rhi && setup.glContext->format().profile() != QSurfaceFormat::CoreProfile) {
            const auto functions = setup.glContext->functions();
            for (auto i = 0, count = rhi->resourceLimit(QRhi::MaxVertexInputs); i < count; ++i) {
                functions->glDisableVertexAttribArray(GLuint(i));
            }
        }
        return rhi;
    }
#endif
    return nullptr;
#endif
}

const char* missingCapability(const QRhi& rhi) {
    if (rhi.driverInfo().deviceType == QRhiDriverInfo::CpuDevice) {
        return "hardware rendering";
    } else if (!rhi.isFeatureSupported(QRhi::IntAttributes)) {
        return "integer attributes";
    } else if (!rhi.isFeatureSupported(QRhi::Instancing)) {
        return "instancing";
    } else if (!rhi.isFeatureSupported(QRhi::ElementIndexUint)) {
        return "32-bit indexes";
    } else if (!rhi.isTextureFormatSupported(QRhiTexture::R8)) {
        return "R8 textures";
    }
    return nullptr;
}

class HeadlessRenderableResource final : public RenderableResource {
public:
    HeadlessRenderableResource(Context& context, Size size)
        : offscreenTexture(
              context.createOffscreenTexture(size, gfx::TextureChannelDataType::UnsignedByte, true, true)) {}

    void bind() override { target().bind(); }
    void swap(QRhiResourceUpdateBatch& batch) override { target().swap(batch); }

    QRhiRenderTarget* getRenderTarget() const override { return target().getRenderTarget(); }

    PremultipliedImage readStillImage() { return offscreenTexture->readStillImage(); }

private:
    RenderableResource& target() const { return offscreenTexture->getResource<RenderableResource>(); }

    std::unique_ptr<gfx::OffscreenTexture> offscreenTexture;
};

} // namespace

std::unique_ptr<DeviceSetup> DeviceSetup::create([[maybe_unused]] const bool vulkan) {
    auto result = std::make_unique<PlatformDeviceSetup>();
    if (qEnvironmentVariableIntValue("QSG_RHI_PREFER_SOFTWARE_RENDERER")) {
        result->flags = QRhi::PreferSoftwareRenderer;
    }
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
    return result;
#else
    if (vulkan) {
#ifdef MLN_QRHI_VULKAN
        auto instance = std::make_unique<QVulkanInstance>();
        if (instance->supportedApiVersion() >= QVersionNumber(1, 1)) {
            instance->setApiVersion(QVersionNumber(1, 1));
        }
        if (!instance->create()) {
            return nullptr;
        }
        result->vulkanInstance = std::move(instance);
        return result;
#else
        return nullptr;
#endif
    }
#ifdef MLN_QRHI_OPENGL
    if (!QOpenGLContext::supportsThreadedOpenGL()) {
        return nullptr;
    }
    auto format = QSurfaceFormat::defaultFormat();
    if (QOpenGLContext::openGLModuleType() == QOpenGLContext::LibGLES) {
        format.setRenderableType(QSurfaceFormat::OpenGLES);
        format.setVersion(3, 0);
    } else {
        format.setRenderableType(QSurfaceFormat::OpenGL);
        format.setVersion(3, 3);
        format.setProfile(QSurfaceFormat::CoreProfile);
    }
    auto surface = std::unique_ptr<QOffscreenSurface>(QRhiGles2InitParams::newFallbackSurface(format));
    // An allocated surface may still have no platform surface behind it.
    if (!surface || !surface->isValid()) {
        return nullptr;
    }
    auto context = std::make_unique<QOpenGLContext>();
    context->setFormat(format);
    context->setScreen(surface->screen());
    if (!context->create()) {
        return nullptr;
    }
    // Qt lets a render thread pull an object that has no thread.
    context->moveToThread(nullptr);
    result->fallbackSurface = std::move(surface);
    result->glContext = std::move(context);
    return result;
#else
    return nullptr;
#endif
#endif
}

std::unique_ptr<HeadlessBackend> HeadlessBackend::create(const DeviceSetup& setup) {
#ifdef Q_OS_MACOS
    const QMacAutoReleasePool pool;
#endif
    const auto& platform = static_cast<const PlatformDeviceSetup&>(setup);
    auto rhi = createRhi(platform);
    if (!rhi) {
        Log::Warning(Event::Render, "QRhi: no device");
    } else if (const auto missing = missingCapability(*rhi)) {
        Log::Warning(Event::Render, std::string("QRhi: ") + rhi->backendName() + " device lacks " + missing);
        rhi.reset();
    } else {
        return std::unique_ptr<HeadlessBackend>(new HeadlessBackend(std::move(rhi), platform.lentContext()));
    }
    returnContext(platform.lentContext());
    return nullptr;
}

HeadlessBackend::HeadlessBackend(std::unique_ptr<QRhi> rhi_, QOpenGLContext* heldContext_)
    : qrhi::RendererBackend(std::move(rhi_)),
      gfx::HeadlessBackend(Size{}),
      heldContext(heldContext_) {}

HeadlessBackend::~HeadlessBackend() {
#ifdef Q_OS_MACOS
    const QMacAutoReleasePool pool;
#endif
    {
        gfx::BackendScope guard{*this, gfx::BackendScope::ScopeType::Implicit};
        resource.reset();
        context.reset();
    }
    rhi.reset();
    returnContext(heldContext);
}

void HeadlessBackend::activate() {
#ifdef Q_OS_MACOS
    framePool = std::make_unique<QMacAutoReleasePool>();
#endif
}

void HeadlessBackend::deactivate() {
#ifdef Q_OS_MACOS
    framePool.reset();
#endif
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

} // namespace qrhi
} // namespace mln
