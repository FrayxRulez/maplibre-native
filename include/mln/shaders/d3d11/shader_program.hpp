#pragma once

#include <mln/d3d11/d3d11.hpp>
#include <mln/d3d11/vertex_attribute.hpp>
#include <mln/shaders/shader_program_base.hpp>
#include <mln/util/containers.hpp>

#include <array>
#include <optional>
#include <string>

struct ID3D10Blob;

namespace mln {
namespace shaders {

/// `index` is both the HLSL semantic index (`A<index>`) and the input slot.
struct AttributeInfo {
    constexpr AttributeInfo(std::size_t index_, gfx::AttributeDataType dataType_, std::size_t id_)
        : index(index_),
          dataType(dataType_),
          id(id_) {}

    std::size_t index;
    gfx::AttributeDataType dataType;
    std::size_t id;
};

/// `index` is the shader resource and sampler slot.
struct TextureInfo {
    constexpr TextureInfo(std::size_t index_, std::size_t id_)
        : index(index_),
          id(id_) {}

    std::size_t index;
    std::size_t id;
};

} // namespace shaders

namespace d3d11 {

class ShaderProgram final : public gfx::ShaderProgramBase {
public:
    ShaderProgram(std::string name,
                  ComPtr<ID3D11VertexShader>,
                  ComPtr<ID3D11PixelShader>,
                  ComPtr<ID3D10Blob> vertexBytecode);
    ~ShaderProgram() noexcept override;

    static constexpr std::string_view Name{"GenericD3D11Shader"};
    const std::string_view typeName() const noexcept override { return Name; }

    ID3D11VertexShader* getVertexShader() const { return vertexShader.Get(); }
    ID3D11PixelShader* getPixelShader() const { return pixelShader.Get(); }

    /// Input layouts are validated against the vertex shader's signature, so they are cached per shader.
    ID3D11InputLayout* getInputLayout(ID3D11Device*,
                                      std::size_t hash,
                                      const D3D11_INPUT_ELEMENT_DESC* elements,
                                      UINT count) const;

    std::optional<size_t> getSamplerLocation(const size_t id) const override;

    const gfx::VertexAttributeArray& getVertexAttributes() const override { return vertexAttributes; }
    const gfx::VertexAttributeArray& getInstanceAttributes() const override { return instanceAttributes; }

    void initVertexAttribute(const shaders::AttributeInfo&);
    void initInstanceAttribute(const shaders::AttributeInfo&);
    void initTexture(const shaders::TextureInfo&);

protected:
    std::string shaderName;
    ComPtr<ID3D11VertexShader> vertexShader;
    ComPtr<ID3D11PixelShader> pixelShader;
    ComPtr<ID3D10Blob> vertexBytecode;

    VertexAttributeArray vertexAttributes;
    VertexAttributeArray instanceAttributes;
    std::array<std::optional<size_t>, shaders::maxTextureCountPerShader> textureBindings;

    mutable mln::unordered_map<std::size_t, ComPtr<ID3D11InputLayout>> inputLayouts;
};

} // namespace d3d11
} // namespace mln
