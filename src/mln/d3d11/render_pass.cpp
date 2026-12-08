#include <mln/d3d11/render_pass.hpp>

#include <mln/d3d11/command_encoder.hpp>
#include <mln/d3d11/context.hpp>
#include <mln/d3d11/renderable_resource.hpp>

#include <algorithm>

namespace mln {
namespace d3d11 {

RenderPass::RenderPass(CommandEncoder& commandEncoder_, const char*, const gfx::RenderPassDescriptor& descriptor_)
    : descriptor(descriptor_),
      commandEncoder(commandEncoder_),
      context(commandEncoder_.getContext()),
      deviceContext(commandEncoder_.getContext().getDeviceContext()) {
    auto& resource = descriptor.renderable.getResource<RenderableResource>();
    resource.bind();

    size = resource.getSize();
    ID3D11RenderTargetView* renderTargetView = resource.getRenderTargetView();
    depthStencilView = resource.getDepthStencilView();

    // A texture rendered in an earlier pass may still be bound as an input, and D3D11 drops a target that is.
    ID3D11ShaderResourceView* const nullViews[maxSlots]{};
    deviceContext->PSSetShaderResources(0, maxSlots, nullViews);

    deviceContext->OMSetRenderTargets(1, &renderTargetView, depthStencilView);

    if (descriptor.clearColor) {
        const auto& c = *descriptor.clearColor;
        const float color[4] = {c.r, c.g, c.b, c.a};
        deviceContext->ClearRenderTargetView(renderTargetView, color);
    }
    if (depthStencilView && (descriptor.clearDepth || descriptor.clearStencil)) {
        const UINT flags = (descriptor.clearDepth ? D3D11_CLEAR_DEPTH : 0) |
                           (descriptor.clearStencil ? D3D11_CLEAR_STENCIL : 0);
        deviceContext->ClearDepthStencilView(depthStencilView,
                                             flags,
                                             descriptor.clearDepth.value_or(1.0f),
                                             static_cast<UINT8>(descriptor.clearStencil.value_or(0)));
    }

    resetState();
    context.performCleanup();
}

RenderPass::~RenderPass() = default;

void RenderPass::resetState() {
    currentVertexShader = nullptr;
    currentPixelShader = nullptr;
    currentInputLayout = nullptr;
    currentTopology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
    currentIndexBuffer = nullptr;
    vertexBuffers.fill(nullptr);
    vertexStrides.fill(0);
    vertexConstantBuffers.fill(nullptr);
    fragmentConstantBuffers.fill(nullptr);
    textures.fill(nullptr);
    samplers.fill(nullptr);
    currentBlendState = nullptr;
    currentDepthStencilState = nullptr;
    currentStencilRef = 0;
    currentRasterizerState = nullptr;
    currentScissor.reset();
    currentDepthRange.reset();

    deviceContext->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
    deviceContext->OMSetDepthStencilState(nullptr, 0);
    deviceContext->RSSetState(nullptr);
}

void RenderPass::clearStencil(uint8_t value) {
    if (depthStencilView) {
        deviceContext->ClearDepthStencilView(depthStencilView, D3D11_CLEAR_STENCIL, 1.0f, value);
    }
}

void RenderPass::setShaders(ID3D11VertexShader* vertexShader, ID3D11PixelShader* pixelShader) {
    if (vertexShader != currentVertexShader) {
        deviceContext->VSSetShader(vertexShader, nullptr, 0);
        currentVertexShader = vertexShader;
    }
    if (pixelShader != currentPixelShader) {
        deviceContext->PSSetShader(pixelShader, nullptr, 0);
        currentPixelShader = pixelShader;
    }
}

void RenderPass::setInputLayout(ID3D11InputLayout* layout) {
    if (layout != currentInputLayout) {
        deviceContext->IASetInputLayout(layout);
        currentInputLayout = layout;
    }
}

void RenderPass::setPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY topology) {
    if (topology != currentTopology) {
        deviceContext->IASetPrimitiveTopology(topology);
        currentTopology = topology;
    }
}

void RenderPass::setIndexBuffer(ID3D11Buffer* buffer) {
    if (buffer != currentIndexBuffer) {
        deviceContext->IASetIndexBuffer(buffer, DXGI_FORMAT_R16_UINT, 0);
        currentIndexBuffer = buffer;
    }
}

void RenderPass::setVertexBuffer(UINT slot, ID3D11Buffer* buffer, UINT stride) {
    if (slot >= vertexBuffers.size()) {
        return;
    }
    if (vertexBuffers[slot] != buffer || vertexStrides[slot] != stride) {
        const UINT offset = 0;
        deviceContext->IASetVertexBuffers(slot, 1, &buffer, &stride, &offset);
        vertexBuffers[slot] = buffer;
        vertexStrides[slot] = stride;
    }
}

void RenderPass::setConstantBuffer(UINT slot, ID3D11Buffer* buffer, bool vertex, bool fragment) {
    if (slot >= maxSlots) {
        return;
    }
    if (vertex && vertexConstantBuffers[slot] != buffer) {
        deviceContext->VSSetConstantBuffers(slot, 1, &buffer);
        vertexConstantBuffers[slot] = buffer;
    }
    if (fragment && fragmentConstantBuffers[slot] != buffer) {
        deviceContext->PSSetConstantBuffers(slot, 1, &buffer);
        fragmentConstantBuffers[slot] = buffer;
    }
}

void RenderPass::setTexture(UINT slot, ID3D11ShaderResourceView* view, ID3D11SamplerState* sampler) {
    if (slot >= maxSlots) {
        return;
    }
    if (textures[slot] != view) {
        deviceContext->PSSetShaderResources(slot, 1, &view);
        textures[slot] = view;
    }
    if (samplers[slot] != sampler) {
        deviceContext->PSSetSamplers(slot, 1, &sampler);
        samplers[slot] = sampler;
    }
}

void RenderPass::setBlendState(ID3D11BlendState* state) {
    if (state != currentBlendState) {
        deviceContext->OMSetBlendState(state, nullptr, 0xFFFFFFFF);
        currentBlendState = state;
    }
}

void RenderPass::setDepthStencilState(ID3D11DepthStencilState* state, UINT stencilRef) {
    if (state != currentDepthStencilState || stencilRef != currentStencilRef) {
        deviceContext->OMSetDepthStencilState(state, stencilRef);
        currentDepthStencilState = state;
        currentStencilRef = stencilRef;
    }
}

void RenderPass::setRasterizerState(ID3D11RasterizerState* state) {
    if (state != currentRasterizerState) {
        deviceContext->RSSetState(state);
        currentRasterizerState = state;
    }
}

void RenderPass::setScissorRect(int32_t x, int32_t y, uint32_t width, uint32_t height) {
    if (width == 0 || height == 0) {
        width = size.width;
        height = size.height;
        x = y = 0;
    }
    const D3D11_RECT rect{x,
                          y,
                          static_cast<LONG>(std::min<uint32_t>(x + width, size.width)),
                          static_cast<LONG>(std::min<uint32_t>(y + height, size.height))};
    if (!currentScissor || currentScissor->left != rect.left || currentScissor->top != rect.top ||
        currentScissor->right != rect.right || currentScissor->bottom != rect.bottom) {
        deviceContext->RSSetScissorRects(1, &rect);
        currentScissor = rect;
    }
}

void RenderPass::setDepthRange(const Range<float>& range) {
    if (range != currentDepthRange) {
        const D3D11_VIEWPORT viewport{0.0f,
                                      0.0f,
                                      static_cast<float>(size.width),
                                      static_cast<float>(size.height),
                                      range.min,
                                      range.max};
        deviceContext->RSSetViewports(1, &viewport);
        currentDepthRange = range;
    }
}

void RenderPass::pushDebugGroup(const char*) {}

void RenderPass::popDebugGroup() {}

} // namespace d3d11
} // namespace mln
