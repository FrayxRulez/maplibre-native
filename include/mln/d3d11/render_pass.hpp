#pragma once

#include <mln/d3d11/d3d11.hpp>
#include <mln/gfx/render_pass.hpp>
#include <mln/util/range.hpp>
#include <mln/util/size.hpp>

#include <array>
#include <optional>

namespace mln {
namespace d3d11 {

class BufferResource;
class CommandEncoder;
class Context;

/// D3D11 has no render pass object: this binds the target, applies the clears, and filters redundant state
/// changes on the immediate context while the pass is open.
class RenderPass final : public gfx::RenderPass {
public:
    RenderPass(CommandEncoder&, const char* name, const gfx::RenderPassDescriptor&);
    ~RenderPass() override;

    const gfx::RenderPassDescriptor& getDescriptor() const { return descriptor; }
    Context& getContext() const { return context; }
    ID3D11DeviceContext* getDeviceContext() const { return deviceContext; }

    void clearStencil(uint8_t value);

    void setShaders(ID3D11VertexShader*, ID3D11PixelShader*);
    void setInputLayout(ID3D11InputLayout*);
    void setPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY);
    void setIndexBuffer(ID3D11Buffer*);
    void setVertexBuffer(UINT slot, ID3D11Buffer*, UINT stride);
    void setConstantBuffer(UINT slot, ID3D11Buffer*, bool vertex, bool fragment);
    void setTexture(UINT slot, ID3D11ShaderResourceView*, ID3D11SamplerState*);
    void setBlendState(ID3D11BlendState*);
    void setDepthStencilState(ID3D11DepthStencilState*, UINT stencilRef);
    void setRasterizerState(ID3D11RasterizerState*);
    void setScissorRect(int32_t x, int32_t y, uint32_t width, uint32_t height);
    void setDepthRange(const Range<float>&);

    /// Forget the cached state after something other than this pass touched the device context.
    void resetState();

private:
    void pushDebugGroup(const char* name) override;
    void popDebugGroup() override;

    gfx::RenderPassDescriptor descriptor;
    CommandEncoder& commandEncoder;
    Context& context;
    ID3D11DeviceContext* deviceContext;
    ID3D11DepthStencilView* depthStencilView = nullptr;
    Size size;

    static constexpr UINT maxSlots = 16;

    ID3D11VertexShader* currentVertexShader = nullptr;
    ID3D11PixelShader* currentPixelShader = nullptr;
    ID3D11InputLayout* currentInputLayout = nullptr;
    D3D11_PRIMITIVE_TOPOLOGY currentTopology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
    ID3D11Buffer* currentIndexBuffer = nullptr;
    std::array<ID3D11Buffer*, maxSlots * 2> vertexBuffers{};
    std::array<UINT, maxSlots * 2> vertexStrides{};
    std::array<ID3D11Buffer*, maxSlots> vertexConstantBuffers{};
    std::array<ID3D11Buffer*, maxSlots> fragmentConstantBuffers{};
    std::array<ID3D11ShaderResourceView*, maxSlots> textures{};
    std::array<ID3D11SamplerState*, maxSlots> samplers{};
    ID3D11BlendState* currentBlendState = nullptr;
    ID3D11DepthStencilState* currentDepthStencilState = nullptr;
    UINT currentStencilRef = 0;
    ID3D11RasterizerState* currentRasterizerState = nullptr;
    std::optional<D3D11_RECT> currentScissor;
    std::optional<Range<float>> currentDepthRange;
};

} // namespace d3d11
} // namespace mln
