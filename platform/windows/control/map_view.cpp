#include "map_view.hpp"
#include <release_source.hpp>

#include <mln/d3d11/context.hpp>
#include <mln/d3d11/renderable_resource.hpp>
#include <mln/d3d11/renderer_backend.hpp>
#include <mln/gfx/backend_scope.hpp>
#include <mln/gfx/renderable.hpp>
#include <mln/map/camera.hpp>
#include <mln/map/map.hpp>
#include <mln/map/map_observer.hpp>
#include <mln/map/map_options.hpp>
#include <mln/renderer/renderer.hpp>
#include <mln/renderer/renderer_frontend.hpp>
#include <mln/storage/resource_options.hpp>
#include <mln/style/style.hpp>
#include <mln/util/client_options.hpp>
#include <mln/util/logging.hpp>
#include <mln/util/run_loop.hpp>

#include <dxgi1_3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <future>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <vector>

namespace mapcontrol {

using mln::d3d11::ComPtr;

namespace {

void check(HRESULT hr, const char* what) {
    if (FAILED(hr)) {
        throw std::runtime_error(std::string(what) + " failed: " + std::to_string(hr));
    }
}

mln::Size physicalSize(uint32_t width, uint32_t height, float pixelRatio) {
    // Zero-sized buffers are not allowed, and a collapsed host still owns a swap chain.
    return {std::max(1u, static_cast<uint32_t>(std::lround(width * pixelRatio))),
            std::max(1u, static_cast<uint32_t>(std::lround(height * pixelRatio)))};
}

class Engine;

class SwapChainResource final : public mln::d3d11::RenderableResource {
public:
    SwapChainResource(ID3D11Device* device_, ID3D11DeviceContext* deviceContext_, mln::Size size_, Engine& engine_)
        : device(device_),
          deviceContext(deviceContext_),
          engine(engine_),
          size(size_),
          requestedSize(size_) {
        ComPtr<IDXGIDevice> dxgiDevice;
        ComPtr<IDXGIAdapter> adapter;
        ComPtr<IDXGIFactory2> factory;
        check(device->QueryInterface(IID_PPV_ARGS(&dxgiDevice)), "QueryInterface(IDXGIDevice)");
        check(dxgiDevice->GetAdapter(&adapter), "GetAdapter");
        check(adapter->GetParent(IID_PPV_ARGS(&factory)), "GetParent(IDXGIFactory2)");

        DXGI_ADAPTER_DESC adapterDesc{};
        adapter->GetDesc(&adapterDesc);
        char name[128]{};
        WideCharToMultiByte(CP_UTF8, 0, adapterDesc.Description, -1, name, sizeof(name) - 1, nullptr, nullptr);
        mln::Log::Info(mln::Event::Render, std::string("D3D11 adapter: ") + name);

        DXGI_SWAP_CHAIN_DESC1 desc{};
        desc.Width = size.width;
        desc.Height = size.height;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = 2;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        desc.Scaling = DXGI_SCALING_STRETCH;
        desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
        desc.Flags = flags;
        check(factory->CreateSwapChainForComposition(device, &desc, nullptr, &swapChain),
              "CreateSwapChainForComposition");

        ComPtr<IDXGISwapChain2> swapChain2;
        check(swapChain.As(&swapChain2), "QueryInterface(IDXGISwapChain2)");
        check(swapChain2->SetMaximumFrameLatency(1), "SetMaximumFrameLatency");
        frameLatency = swapChain2->GetFrameLatencyWaitableObject();

        createTarget();
    }

    ~SwapChainResource() override { CloseHandle(frameLatency); }

    IDXGISwapChain1* getSwapChain() const { return swapChain.Get(); }
    HANDLE getFrameLatencyWaitable() const { return frameLatency; }
    void setRequestedSize(mln::Size size_) { requestedSize = size_; }

    void bind() override {
        if (requestedSize != size) {
            resize();
        }
    }

    void swap() override;

    ID3D11RenderTargetView* getRenderTargetView() const override { return renderTargetView.Get(); }
    ID3D11DepthStencilView* getDepthStencilView() const override { return depthStencilView.Get(); }
    mln::Size getSize() const override { return size; }

private:
    // The map thread waits for a free buffer before it renders, so Present never blocks it, nor the atlas uploads
    // that worker threads make on the same device and serialize behind D3D's lock.
    static constexpr UINT flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;

    void createTarget() {
        ComPtr<ID3D11Texture2D> backBuffer;
        check(swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer)), "GetBuffer");
        check(device->CreateRenderTargetView(backBuffer.Get(), nullptr, &renderTargetView), "CreateRenderTargetView");

        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = size.width;
        desc.Height = size.height;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        ComPtr<ID3D11Texture2D> depthStencil;
        check(device->CreateTexture2D(&desc, nullptr, &depthStencil), "CreateTexture2D(depth)");
        check(device->CreateDepthStencilView(depthStencil.Get(), nullptr, &depthStencilView), "CreateDepthStencilView");
    }

    void resize() {
        // ResizeBuffers fails while any view of the back buffer is alive, including the one bound to the context.
        deviceContext->OMSetRenderTargets(0, nullptr, nullptr);
        renderTargetView.Reset();
        depthStencilView.Reset();
        deviceContext->Flush();

        size = requestedSize;
        // The flag has to be repeated, or ResizeBuffers fails with E_INVALIDARG.
        check(swapChain->ResizeBuffers(0, size.width, size.height, DXGI_FORMAT_UNKNOWN, flags), "ResizeBuffers");
        createTarget();
    }

    ID3D11Device* const device;
    ID3D11DeviceContext* const deviceContext;
    Engine& engine;
    ComPtr<IDXGISwapChain1> swapChain;
    ComPtr<ID3D11RenderTargetView> renderTargetView;
    ComPtr<ID3D11DepthStencilView> depthStencilView;
    HANDLE frameLatency = nullptr;
    mln::Size size;
    mln::Size requestedSize;
};

class Backend final : public mln::d3d11::RendererBackend, public mln::gfx::Renderable {
public:
    Backend(mln::Size size, Engine& engine)
        : mln::d3d11::RendererBackend(mln::gfx::ContextMode::Unique),
          mln::gfx::Renderable(size, nullptr) {
        setResource(std::make_unique<SwapChainResource>(getDevice(), getDeviceContext(), size, engine));
    }

    ~Backend() override {
        mln::gfx::BackendScope guard{*this, mln::gfx::BackendScope::ScopeType::Implicit};
        resource.reset();
        context.reset();
    }

    SwapChainResource& swapChainResource() const { return getResource<SwapChainResource>(); }

    void setFramebufferSize(mln::Size size) {
        setRenderableSize(size);
        swapChainResource().setRequestedSize(size);
    }

    mln::gfx::Renderable& getDefaultRenderable() override { return *this; }

protected:
    void activate() override {}
    void deactivate() override {}
};

/// The tail matters more than the average for panning, so the meter reports both, once a second.
class FrameMeter {
public:
    void add(double milliseconds) {
        frames.push_back(milliseconds);
        const auto now = std::chrono::steady_clock::now();
        if (now - reported < std::chrono::seconds(1)) {
            return;
        }
        std::sort(frames.begin(), frames.end());
        double total = 0;
        for (const double frame : frames) {
            total += frame;
        }
        const auto slow = frames.end() - std::upper_bound(frames.begin(), frames.end(), 1000.0 / 60);
        const double p95 = frames[std::min(frames.size() - 1, frames.size() * 95 / 100)];
        std::ostringstream oss;
        oss.precision(2);
        oss << std::fixed << "Frames: " << frames.size() << ", avg " << total / frames.size() << "ms, p95 " << p95
            << "ms, max " << frames.back() << "ms, over 16.7ms: " << slow;
        mln::Log::Info(mln::Event::Render, oss.str());
        frames.clear();
        reported = now;
    }

private:
    std::vector<double> frames;
    std::chrono::steady_clock::time_point reported = std::chrono::steady_clock::now();
};

/// Everything that lives on the map thread. Work reaches it through the run loop with a weak reference, because tasks
/// still queued when the view closes run, or are dropped, after the engine is gone.
class Engine final : public mln::RendererFrontend, public mln::MapObserver {
public:
    Engine(const MapViewOptions& options, mln::util::RunLoop& loop_)
        : loop(loop_),
          pixelRatio(options.pixelRatio),
          cameraChanged(options.cameraChanged) {
        backend = std::make_unique<Backend>(physicalSize(options.width, options.height, pixelRatio), *this);
        renderer = std::make_unique<mln::Renderer>(*backend, pixelRatio);

        wait = CreateThreadpoolWait(&onFrameLatency, this, nullptr);
        if (!wait) {
            throw std::runtime_error("CreateThreadpoolWait failed");
        }

        mln::ResourceOptions resourceOptions;
        resourceOptions.withCachePath(options.cachePath).withAssetPath(options.assetPath);
        if (options.reader) {
            mln::telegram::registerReleaseFileSources();
            release = std::make_shared<mln::telegram::MapRelease>(options.index, options.glyphsSize, options.reader);
            resourceOptions.withPlatformContext(release.get());
        }

        map = std::make_unique<mln::Map>(*this,
                                         *this,
                                         mln::MapOptions()
                                             .withMapMode(mln::MapMode::Continuous)
                                             .withSize({options.width, options.height})
                                             .withPixelRatio(pixelRatio),
                                         resourceOptions);
        map->jumpTo(mln::CameraOptions()
                        .withCenter(mln::LatLng{options.latitude, options.longitude})
                        .withZoom(options.zoom));
        if (!options.styleJson.empty()) {
            map->getStyle().loadJSON(options.styleJson);
        } else {
            map->getStyle().loadURL(options.styleUrl);
        }
    }

    ~Engine() override {
        // No callback may post into the loop once the engine is gone.
        SetThreadpoolWait(wait, nullptr, nullptr);
        WaitForThreadpoolWaitCallbacks(wait, TRUE);
        CloseThreadpoolWait(wait);

        map.reset();
        reset();
        backend.reset();
    }

    /// Separate from the constructor, which cannot hand out a weak reference to itself.
    void start(const std::shared_ptr<Engine>& self) {
        weakSelf = self;
        armWait();
    }

    IDXGISwapChain1* swapChain() const { return backend->swapChainResource().getSwapChain(); }
    mln::Map& getMap() { return *map; }

    void resize(uint32_t width, uint32_t height) {
        backend->setFramebufferSize(physicalSize(width, height, pixelRatio));
        map->setSize({std::max(1u, width), std::max(1u, height)});
    }

    // SwapChainResource::swap() presented a frame, which took the free buffer.
    void onPresented() {
        bufferFree = false;
        armWait();
    }

    // mln::RendererFrontend
    void reset() override {
        if (renderer) {
            mln::gfx::BackendScope guard{*backend, mln::gfx::BackendScope::ScopeType::Implicit};
            renderer.reset();
        }
    }

    void setObserver(mln::RendererObserver& observer) override { renderer->setObserver(&observer); }

    void update(std::shared_ptr<mln::UpdateParameters> parameters_) override {
        parameters = std::move(parameters_);
        dirty = true;
        scheduleRender();
    }

    const mln::TaggedScheduler& getThreadPool() const override { return backend->getThreadPool(); }

    // mln::MapObserver
    void onDidFailLoadingMap(mln::MapLoadError, const std::string& message) override {
        mln::Log::Error(mln::Event::General, "Map failed to load: " + message);
    }

    // A drag moves the camera once per input event, each a change of its own, so the rest is reported when the
    // gesture ends rather than after every step.
    void onCameraWillChange(CameraChangeMode) override { reportCamera(true); }

    void onCameraDidChange(CameraChangeMode) override {
        if (map && !map->isGestureInProgress()) {
            reportCamera(false);
        }
    }

    void setGestureInProgress(bool inProgress) {
        map->setGestureInProgress(inProgress);
        if (inProgress) {
            return;
        }
        // A map left almost straight was meant to be, and there is no compass to straighten it with.
        constexpr double snap = 7;
        const double bearing = map->getCameraOptions().bearing.value_or(0);
        if (bearing != 0 && std::abs(bearing) < snap) {
            map->easeTo(mln::CameraOptions().withBearing(0.0),
                        mln::AnimationOptions(std::chrono::milliseconds(200)));
        } else {
            reportCamera(false);
        }
    }

    void tiltBy(double bearing, double pitch) {
        const auto camera = map->getCameraOptions();
        map->jumpTo(mln::CameraOptions()
                        .withBearing(camera.bearing.value_or(0) + bearing)
                        .withPitch(std::clamp(camera.pitch.value_or(0) + pitch, 0.0, 60.0)));
    }

    void reportCamera(bool moving) {
        // The map reports changes while it is being constructed, before there is one to read.
        if (!map || !cameraChanged || (moving && cameraMoving)) {
            return;
        }
        cameraMoving = moving;
        const auto camera = map->getCameraOptions();
        cameraChanged(moving, camera.center->latitude(), camera.center->longitude(), *camera.zoom);
    }

private:
    static void CALLBACK onFrameLatency(PTP_CALLBACK_INSTANCE, void* context, PTP_WAIT, TP_WAIT_RESULT) {
        auto* const engine = static_cast<Engine*>(context);
        engine->loop.invoke([weak = engine->weakSelf] {
            if (auto self = weak.lock()) {
                self->bufferFree = true;
                self->scheduleRender();
            }
        });
    }

    void armWait() { SetThreadpoolWait(wait, backend->swapChainResource().getFrameLatencyWaitable(), nullptr); }

    // Updates arrive many times per frame during a gesture; they coalesce into one render per free buffer.
    void scheduleRender() {
        if (!dirty || !bufferFree || renderPosted) {
            return;
        }
        renderPosted = true;
        loop.invoke([weak = weakSelf] {
            if (auto self = weak.lock()) {
                self->renderPosted = false;
                self->render();
            }
        });
    }

    void render() {
        if (!dirty || !bufferFree || !renderer || !parameters) {
            return;
        }
        dirty = false;
        const auto started = std::chrono::steady_clock::now();
        {
            mln::gfx::BackendScope guard{*backend, mln::gfx::BackendScope::ScopeType::Implicit};
            // A render can call update() and replace the parameters while still reading them.
            auto current = parameters;
            renderer->render(current);
        }
        meter.add(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count());
    }

    mln::util::RunLoop& loop;
    const float pixelRatio;
    const CameraChanged cameraChanged;
    bool cameraMoving = false;
    std::weak_ptr<Engine> weakSelf;

    std::unique_ptr<Backend> backend;
    std::unique_ptr<mln::Renderer> renderer;
    // Its address is the map's platform context, so it outlives the map.
    std::shared_ptr<mln::telegram::MapRelease> release;
    std::unique_ptr<mln::Map> map;
    std::shared_ptr<mln::UpdateParameters> parameters;
    PTP_WAIT wait = nullptr;
    FrameMeter meter;

    bool dirty = false;
    bool bufferFree = false;
    bool renderPosted = false;
};

void SwapChainResource::swap() {
    const HRESULT hr = swapChain->Present(1, 0);
    if (FAILED(hr)) {
        mln::Log::Error(mln::Event::Render, "D3D11 Present failed: " + std::to_string(hr));
    }
    engine.onPresented();
}

} // namespace

class MapView::Impl {
public:
    explicit Impl(const MapViewOptions& options) {
        std::promise<void> started;
        auto ready = started.get_future();
        thread = std::thread([this, options, &started] {
            mln::util::RunLoop runLoop(mln::util::RunLoop::Type::New);
            std::shared_ptr<Engine> engine_;
            // Only start-up failures go back to the constructor. Once the view holds the loop, a throw ends the
            // process rather than leave the destructor stopping a loop that is gone.
            try {
                engine_ = std::make_shared<Engine>(options, runLoop);
                engine_->start(engine_);
            } catch (...) {
                started.set_exception(std::current_exception());
                return;
            }

            loop = &runLoop;
            engine = engine_;
            swapChain = engine_->swapChain();
            started.set_value();

            runLoop.run();
            engine_.reset();
        });

        try {
            ready.get();
        } catch (...) {
            thread.join();
            throw;
        }
    }

    ~Impl() {
        loop->stop();
        thread.join();
    }

    template <typename Fn>
    void post(Fn&& fn) {
        loop->invoke([weak = engine, fn = std::forward<Fn>(fn)] {
            if (auto self = weak.lock()) {
                fn(*self);
            }
        });
    }

    std::thread thread;
    mln::util::RunLoop* loop = nullptr;
    std::weak_ptr<Engine> engine;
    ComPtr<IDXGISwapChain1> swapChain;
};

MapView::MapView(const MapViewOptions& options)
    : impl(std::make_unique<Impl>(options)) {}

MapView::~MapView() = default;

IDXGISwapChain1* MapView::swapChain() const {
    return impl->swapChain.Get();
}

void MapView::resize(uint32_t width, uint32_t height) {
    impl->post([width, height](Engine& engine) { engine.resize(width, height); });
}

void MapView::moveBy(double dx, double dy) {
    impl->post([dx, dy](Engine& engine) { engine.getMap().moveBy(mln::ScreenCoordinate{dx, dy}); });
}

void MapView::scaleBy(double scale, double x, double y, bool animated) {
    impl->post([scale, x, y, animated](Engine& engine) {
        mln::AnimationOptions animation;
        if (animated) {
            animation.duration = std::chrono::milliseconds(300);
        }
        engine.getMap().scaleBy(scale, mln::ScreenCoordinate{x, y}, animation);
    });
}

void MapView::tiltBy(double bearing, double pitch) {
    impl->post([bearing, pitch](Engine& engine) { engine.tiltBy(bearing, pitch); });
}

void MapView::setGestureInProgress(bool inProgress) {
    impl->post([inProgress](Engine& engine) { engine.setGestureInProgress(inProgress); });
}

void MapView::flyTo(double latitude, double longitude, double zoom, bool animated) {
    impl->post([latitude, longitude, zoom, animated](Engine& engine) {
        auto camera = mln::CameraOptions().withCenter(mln::LatLng{latitude, longitude});
        if (!std::isnan(zoom)) {
            camera.withZoom(zoom);
        }
        if (animated) {
            engine.getMap().flyTo(camera, mln::AnimationOptions(std::chrono::milliseconds(600)));
        } else {
            engine.getMap().jumpTo(camera);
        }
    });
}

} // namespace mapcontrol
