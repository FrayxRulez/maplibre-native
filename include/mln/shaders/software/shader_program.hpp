#pragma once

#include <mln/shaders/shader_program_base.hpp>
#include <mln/software/rasterizer.hpp>
#include <mln/software/vertex_attribute.hpp>

#include <array>
#include <optional>
#include <string>

namespace mln {
namespace shaders {

/// `index` is the attribute's slot in `software::ShaderInputs::attributes`, read by the program's vertex function.
struct AttributeInfo {
    constexpr AttributeInfo(std::size_t index_, gfx::AttributeDataType dataType_, std::size_t id_)
        : index(index_),
          dataType(dataType_),
          id(id_) {}

    std::size_t index;
    gfx::AttributeDataType dataType;
    std::size_t id;
};

/// `index` is the texture's slot in `software::ShaderInputs::textures`, sampled by the program.
struct TextureInfo {
    constexpr TextureInfo(std::size_t index_, std::size_t id_)
        : index(index_),
          id(id_) {}

    std::size_t index;
    std::size_t id;
};

} // namespace shaders

namespace software {

/// A program variant: the C++ stages of a shader and the attributes this variant reads from vertex buffers. A
/// property the variant reads from a uniform buffer has no attribute, so its drawables bind nothing for it.
class ShaderProgram final : public gfx::ShaderProgramBase {
public:
    ShaderProgram(std::string name, const Program& program);
    ~ShaderProgram() noexcept override;

    static constexpr std::string_view Name{"GenericSoftwareShader"};
    const std::string_view typeName() const noexcept override { return Name; }

    const std::string& getName() const { return shaderName; }
    const Program& getProgram() const { return program; }

    std::optional<size_t> getSamplerLocation(const size_t id) const override;

    const gfx::VertexAttributeArray& getVertexAttributes() const override { return vertexAttributes; }
    const gfx::VertexAttributeArray& getInstanceAttributes() const override { return instanceAttributes; }

    void initVertexAttribute(const shaders::AttributeInfo&);
    void initTexture(const shaders::TextureInfo&);

protected:
    std::string shaderName;
    Program program;

    VertexAttributeArray vertexAttributes;
    VertexAttributeArray instanceAttributes;
    std::array<std::optional<size_t>, shaders::maxTextureCountPerShader> textureBindings;
};

} // namespace software
} // namespace mln
