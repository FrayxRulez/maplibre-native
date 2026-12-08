#pragma once

#include <mln/d3d11/d3d11.hpp>
#include <mln/gfx/renderer_backend.hpp>

namespace mln {

class ProgramParameters;

namespace d3d11 {

class RendererBackend : public gfx::RendererBackend {
public:
    /// Creates a hardware device of its own.
    explicit RendererBackend(gfx::ContextMode);

    /// Renders with a device the host already owns, so the map shares its adapter, device-loss handling and
    /// resources with the rest of the host's composition. The immediate context must be multithread protected,
    /// because glyph and icon atlases are uploaded from worker threads.
    RendererBackend(gfx::ContextMode, ID3D11Device*);

    ~RendererBackend() override;

    void initShaders(gfx::ShaderRegistry&, const ProgramParameters&) override;

    ID3D11Device* getDevice() const { return device.Get(); }
    ID3D11DeviceContext* getDeviceContext() const { return deviceContext.Get(); }
    D3D_FEATURE_LEVEL getFeatureLevel() const { return featureLevel; }

protected:
    std::unique_ptr<gfx::Context> createContext() override;

    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> deviceContext;
    D3D_FEATURE_LEVEL featureLevel = D3D_FEATURE_LEVEL_10_0;
};

} // namespace d3d11
} // namespace mln
