#include "glfw_d3d11_backend.hpp"

#include <mln/d3d11/context.hpp>
#include <mln/d3d11/renderable_resource.hpp>
#include <mln/gfx/backend_scope.hpp>
#include <mln/util/logging.hpp>

#include <dxgi1_5.h>

#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

#include <algorithm>
#include <sstream>
#include <stdexcept>
#include <string>

using mln::d3d11::ComPtr;

namespace {

mln::Size framebufferSize(GLFWwindow* window) {
    int width = 0;
    int height = 0;
    glfwGetFramebufferSize(window, &width, &height);
    return {static_cast<uint32_t>(width), static_cast<uint32_t>(height)};
}

void check(HRESULT hr, const char* what) {
    if (FAILED(hr)) {
        throw std::runtime_error(std::string(what) + " failed: " + std::to_string(hr));
    }
}

} // namespace

class GLFWD3D11RenderableResource final : public mln::d3d11::RenderableResource {
public:
    GLFWD3D11RenderableResource(ID3D11Device* device_, ID3D11DeviceContext* deviceContext_, HWND hwnd, mln::Size size_, bool capFrameRate_)
        : device(device_),
          deviceContext(deviceContext_),
          size(size_),
          requestedSize(size_),
          capFrameRate(capFrameRate_) {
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

        ComPtr<IDXGIFactory5> factory5;
        BOOL tearing = FALSE;
        if (SUCCEEDED(factory.As(&factory5))) {
            factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tearing, sizeof(tearing));
        }
        allowTearing = tearing;

        DXGI_SWAP_CHAIN_DESC1 desc{};
        desc.Width = size.width;
        desc.Height = size.height;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = 2;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
        desc.Flags = swapChainFlags();
        check(factory->CreateSwapChainForHwnd(device, hwnd, &desc, nullptr, nullptr, &swapChain),
              "CreateSwapChainForHwnd");
        factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);

        createTargets();
    }

    void setRequestedSize(mln::Size size_) { requestedSize = size_; }

    void bind() override {
        if (requestedSize != size && !requestedSize.isEmpty()) {
            resize();
        }
    }

    void swap() override {
        // Present blocks once the GPU falls frames behind, so its time is the GPU's share of a slow frame.
        const double started = glfwGetTime();
        const HRESULT hr = capFrameRate ? swapChain->Present(1, 0)
                                        : swapChain->Present(0, allowTearing ? DXGI_PRESENT_ALLOW_TEARING : 0);
        if (FAILED(hr)) {
            mln::Log::Error(mln::Event::Render, "D3D11 Present failed: " + std::to_string(hr));
        }
        const double now = glfwGetTime();
        presentTotal += now - started;
        presentMax = std::max(presentMax, now - started);
        presents++;
        if (now - presentReported >= 1) {
            std::ostringstream oss;
            oss.precision(2);
            oss << std::fixed << "Present: avg " << 1000 * presentTotal / presents << "ms, max " << 1000 * presentMax
                << "ms";
            mln::Log::Info(mln::Event::Render, oss.str());
            presentTotal = presentMax = 0;
            presents = 0;
            presentReported = now;
        }
    }

    ID3D11RenderTargetView* getRenderTargetView() const override { return renderTargetView.Get(); }
    ID3D11DepthStencilView* getDepthStencilView() const override { return depthStencilView.Get(); }
    mln::Size getSize() const override { return size; }

private:
    UINT swapChainFlags() const { return allowTearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0; }

    void createTargets() {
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
        check(swapChain->ResizeBuffers(0, size.width, size.height, DXGI_FORMAT_UNKNOWN, swapChainFlags()),
              "ResizeBuffers");
        createTargets();
    }

    ID3D11Device* device;
    ID3D11DeviceContext* deviceContext;
    ComPtr<IDXGISwapChain1> swapChain;
    ComPtr<ID3D11RenderTargetView> renderTargetView;
    ComPtr<ID3D11DepthStencilView> depthStencilView;
    mln::Size size;
    mln::Size requestedSize;
    bool capFrameRate;
    bool allowTearing = false;
    double presentTotal = 0;
    double presentMax = 0;
    double presentReported = 0;
    int presents = 0;
};

GLFWD3D11Backend::GLFWD3D11Backend(GLFWwindow* window, const bool capFrameRate)
    : mln::d3d11::RendererBackend(mln::gfx::ContextMode::Unique),
      mln::gfx::Renderable(framebufferSize(window), nullptr) {
    setResource(std::make_unique<GLFWD3D11RenderableResource>(
        getDevice(), getDeviceContext(), glfwGetWin32Window(window), getSize(), capFrameRate));
}

GLFWD3D11Backend::~GLFWD3D11Backend() {
    mln::gfx::BackendScope guard{*this, mln::gfx::BackendScope::ScopeType::Implicit};
    resource.reset();
    context.reset();
}

void GLFWD3D11Backend::setFramebufferSize(const mln::Size newSize) {
    setRenderableSize(newSize);
    getResource<GLFWD3D11RenderableResource>().setRequestedSize(newSize);
}

namespace mln {
namespace gfx {

template <>
std::unique_ptr<GLFWBackend> Backend::Create<mln::gfx::Backend::Type::D3D11>(GLFWwindow* window, bool capFrameRate) {
    return std::make_unique<GLFWD3D11Backend>(window, capFrameRate);
}

} // namespace gfx
} // namespace mln
