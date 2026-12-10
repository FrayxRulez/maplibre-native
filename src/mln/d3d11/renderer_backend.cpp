#include <mln/d3d11/renderer_backend.hpp>

#include <mln/d3d11/context.hpp>
#include <mln/gfx/shader_registry.hpp>
#include <mln/shaders/d3d11/background.hpp>
#include <mln/shaders/d3d11/circle.hpp>
#include <mln/shaders/d3d11/clipping_mask.hpp>
#include <mln/shaders/d3d11/fill.hpp>
#include <mln/shaders/d3d11/fill_extrusion.hpp>
#include <mln/shaders/d3d11/globe_depth.hpp>
#include <mln/shaders/d3d11/hillshade.hpp>
#include <mln/shaders/d3d11/hillshade_prepare.hpp>
#include <mln/shaders/d3d11/line.hpp>
#include <mln/shaders/d3d11/shader_group.hpp>
#include <mln/shaders/d3d11/sky.hpp>
#include <mln/shaders/d3d11/symbol.hpp>
#include <mln/util/logging.hpp>

#include <d3d11_4.h>
#include <dxgi1_6.h>

#include <cstdlib>
#include <stdexcept>
#include <string>

namespace mln {
namespace d3d11 {

namespace {

void enableMultithreadProtection(ID3D11DeviceContext* deviceContext) {
    ComPtr<ID3D11Multithread> multithread;
    if (SUCCEEDED(deviceContext->QueryInterface(IID_PPV_ARGS(&multithread)))) {
        multithread->SetMultithreadProtected(TRUE);
    }
}

/// MLN_D3D11_LOW_POWER picks the integrated GPU on a hybrid machine, which otherwise depends on the per-app setting.
ComPtr<IDXGIAdapter1> preferredAdapter() {
    if (!std::getenv("MLN_D3D11_LOW_POWER")) {
        return {};
    }
    ComPtr<IDXGIFactory6> factory;
    ComPtr<IDXGIAdapter1> adapter;
    if (FAILED(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory))) ||
        FAILED(factory->EnumAdapterByGpuPreference(0, DXGI_GPU_PREFERENCE_MINIMUM_POWER, IID_PPV_ARGS(&adapter)))) {
        return {};
    }
    return adapter;
}

} // namespace

RendererBackend::RendererBackend(const gfx::ContextMode contextMode_)
    : gfx::RendererBackend(contextMode_) {
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    if (std::getenv("MLN_D3D11_DEBUG")) {
        flags |= D3D11_CREATE_DEVICE_DEBUG;
    }

    static constexpr D3D_FEATURE_LEVEL levels[] = {
        D3D_FEATURE_LEVEL_11_1,
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1,
        D3D_FEATURE_LEVEL_10_0,
    };

    const auto adapter = preferredAdapter();
    // An explicit adapter requires the unknown driver type.
    HRESULT hr = D3D11CreateDevice(adapter.Get(),
                                   adapter ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE,
                                   nullptr,
                                   flags,
                                   levels,
                                   static_cast<UINT>(std::size(levels)),
                                   D3D11_SDK_VERSION,
                                   &device,
                                   &featureLevel,
                                   &deviceContext);
    if (FAILED(hr)) {
        Log::Warning(Event::Render, "D3D11: no hardware device, falling back to WARP");
        hr = D3D11CreateDevice(nullptr,
                               D3D_DRIVER_TYPE_WARP,
                               nullptr,
                               flags,
                               levels,
                               static_cast<UINT>(std::size(levels)),
                               D3D11_SDK_VERSION,
                               &device,
                               &featureLevel,
                               &deviceContext);
    }
    if (FAILED(hr)) {
        throw std::runtime_error("D3D11CreateDevice failed: " + std::to_string(hr));
    }

    enableMultithreadProtection(deviceContext.Get());
}

RendererBackend::RendererBackend(const gfx::ContextMode contextMode_, ID3D11Device* device_)
    : gfx::RendererBackend(contextMode_),
      device(device_) {
    device->GetImmediateContext(&deviceContext);
    featureLevel = device->GetFeatureLevel();
    enableMultithreadProtection(deviceContext.Get());
}

RendererBackend::~RendererBackend() = default;

std::unique_ptr<gfx::Context> RendererBackend::createContext() {
    return std::make_unique<d3d11::Context>(*this);
}

namespace {

template <shaders::BuiltIn... ShaderID>
void registerTypes(gfx::ShaderRegistry& registry, const ProgramParameters& programParameters) {
    (
        [&]() {
            using namespace std::string_literals;
            using ShaderClass = shaders::ShaderSource<ShaderID, gfx::Backend::Type::D3D11>;
            auto group = std::make_shared<ShaderGroup<ShaderID>>(programParameters);
            if (!registry.registerShaderGroup(std::move(group), ShaderClass::name)) {
                throw std::runtime_error("Failed to register "s + ShaderClass::name + " with shader registry!");
            }
        }(),
        ...);
}

// Symbol layers refuse to build drawables unless the collision groups exist. Until those shaders are ported, a
// group that yields no shader lets the labels through and skips only the debug boxes.
class UnportedShaderGroup final : public gfx::ShaderGroup {};

void registerUnported(gfx::ShaderRegistry& registry, std::initializer_list<const char*> names) {
    for (const auto* name : names) {
        (void)registry.registerShaderGroup(std::make_shared<UnportedShaderGroup>(), name);
    }
}

} // namespace

void RendererBackend::initShaders(gfx::ShaderRegistry& shaders, const ProgramParameters& programParameters) {
    registerTypes<shaders::BuiltIn::BackgroundShader,
                  shaders::BuiltIn::CircleShader,
                  shaders::BuiltIn::ClippingMaskProgram,
                  shaders::BuiltIn::FillShader,
                  shaders::BuiltIn::FillOutlineShader,
                  shaders::BuiltIn::FillPatternShader,
                  shaders::BuiltIn::FillOutlinePatternShader,
                  shaders::BuiltIn::FillExtrusionShader,
                  shaders::BuiltIn::GlobeDepthShader,
                  shaders::BuiltIn::HillshadeShader,
                  shaders::BuiltIn::HillshadePrepareShader,
                  shaders::BuiltIn::LineShader,
                  shaders::BuiltIn::LineSDFShader,
                  shaders::BuiltIn::SkyShader,
                  shaders::BuiltIn::AtmosphereShader,
                  shaders::BuiltIn::SymbolIconShader,
                  shaders::BuiltIn::SymbolSDFShader,
                  shaders::BuiltIn::SymbolTextAndIconShader>(shaders, programParameters);
    registerUnported(shaders, {"CollisionBoxShader", "CollisionCircleShader"});
}

} // namespace d3d11
} // namespace mln
