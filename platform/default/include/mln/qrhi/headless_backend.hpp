#pragma once

#include <mln/qrhi/renderer_backend.hpp>
#include <mln/gfx/headless_backend.hpp>

#include <memory>

QT_BEGIN_NAMESPACE
class QOpenGLContext;
#ifdef Q_OS_MACOS
class QMacAutoReleasePool;
#endif
QT_END_NAMESPACE

namespace mln {
namespace qrhi {

/// The GUI-thread parts of a device, used by one render thread at a time: create and destroy it on the GUI thread,
/// once its render threads have joined.
class DeviceSetup {
public:
    static std::unique_ptr<DeviceSetup> create(bool vulkan);
    virtual ~DeviceSetup() = default;

    DeviceSetup(const DeviceSetup&) = delete;
    DeviceSetup& operator=(const DeviceSetup&) = delete;

    /// Whether the setup holds an OpenGL offscreen surface, whose native parts can sit on any screen: join the render
    /// threads before Qt removes a screen.
    virtual bool hasSurface() const = 0;

protected:
    DeviceSetup() = default;
};

class HeadlessBackend final : public qrhi::RendererBackend, public gfx::HeadlessBackend {
public:
    /// Creates the device on the calling render thread; null when it fails or lacks what the renderer needs.
    static std::unique_ptr<HeadlessBackend> create(const DeviceSetup&);
    ~HeadlessBackend() override;

    gfx::Renderable& getDefaultRenderable() override;

    PremultipliedImage readStillImage() override;
    gfx::RendererBackend* getRendererBackend() override;

private:
    HeadlessBackend(std::unique_ptr<QRhi>, QOpenGLContext* heldContext);

    void activate() override;
    void deactivate() override;
    void ensureResource();

    QOpenGLContext* heldContext = nullptr;

#ifdef Q_OS_MACOS
    std::unique_ptr<QMacAutoReleasePool> framePool;
#endif
};

} // namespace qrhi
} // namespace mln
