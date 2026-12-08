#include <mln/shaders/d3d11/shader_program.hpp>

#include <mln/util/logging.hpp>

#include <d3dcommon.h>

#include <cassert>

namespace mln {
namespace d3d11 {

ShaderProgram::ShaderProgram(std::string name,
                             ComPtr<ID3D11VertexShader> vertexShader_,
                             ComPtr<ID3D11PixelShader> pixelShader_,
                             ComPtr<ID3D10Blob> vertexBytecode_)
    : ShaderProgramBase(),
      shaderName(std::move(name)),
      vertexShader(std::move(vertexShader_)),
      pixelShader(std::move(pixelShader_)),
      vertexBytecode(std::move(vertexBytecode_)) {}

ShaderProgram::~ShaderProgram() noexcept = default;

ID3D11InputLayout* ShaderProgram::getInputLayout(ID3D11Device* device,
                                                 std::size_t hash,
                                                 const D3D11_INPUT_ELEMENT_DESC* elements,
                                                 UINT count) const {
    auto& layout = inputLayouts[hash];
    if (!layout) {
        const HRESULT hr = device->CreateInputLayout(
            elements, count, vertexBytecode->GetBufferPointer(), vertexBytecode->GetBufferSize(), &layout);
        if (FAILED(hr)) {
            Log::Error(Event::Shader, shaderName + " CreateInputLayout failed: " + std::to_string(hr));
            assert(false);
            inputLayouts.erase(hash);
            return nullptr;
        }
    }
    return layout.Get();
}

std::optional<size_t> ShaderProgram::getSamplerLocation(const size_t id) const {
    return (id < textureBindings.size()) ? textureBindings[id] : std::nullopt;
}

void ShaderProgram::initVertexAttribute(const shaders::AttributeInfo& info) {
    const auto index = static_cast<int>(info.index);
#if !defined(NDEBUG)
    vertexAttributes.visitAttributes([&](const gfx::VertexAttribute& attrib) { assert(attrib.getIndex() != index); });
#endif
    vertexAttributes.set(info.id, index, info.dataType, 1);
}

void ShaderProgram::initInstanceAttribute(const shaders::AttributeInfo& info) {
    const auto index = static_cast<int>(info.index);
#if !defined(NDEBUG)
    instanceAttributes.visitAttributes([&](const gfx::VertexAttribute& attrib) { assert(attrib.getIndex() != index); });
#endif
    instanceAttributes.set(info.id, index, info.dataType, 1);
}

void ShaderProgram::initTexture(const shaders::TextureInfo& info) {
    assert(info.id < textureBindings.size());
    if (info.id < textureBindings.size()) {
        textureBindings[info.id] = info.index;
    }
}

} // namespace d3d11
} // namespace mln
