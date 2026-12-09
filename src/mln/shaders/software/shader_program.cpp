#include <mln/shaders/software/shader_program.hpp>

#include <cassert>

namespace mln {
namespace software {

ShaderProgram::ShaderProgram(std::string name, const Program& program_)
    : ShaderProgramBase(),
      shaderName(std::move(name)),
      program(program_) {}

ShaderProgram::~ShaderProgram() noexcept = default;

std::optional<size_t> ShaderProgram::getSamplerLocation(const size_t id) const {
    return (id < textureBindings.size()) ? textureBindings[id] : std::nullopt;
}

void ShaderProgram::initVertexAttribute(const shaders::AttributeInfo& info) {
    assert(info.index < maxAttributes);
    const auto index = static_cast<int>(info.index);
#if !defined(NDEBUG)
    vertexAttributes.visitAttributes([&](const gfx::VertexAttribute& attrib) { assert(attrib.getIndex() != index); });
#endif
    vertexAttributes.set(info.id, index, info.dataType, 1);
}

void ShaderProgram::initTexture(const shaders::TextureInfo& info) {
    assert(info.id < textureBindings.size() && info.index < maxTextures);
    if (info.id < textureBindings.size() && info.index < maxTextures) {
        textureBindings[info.id] = info.index;
    }
}

} // namespace software
} // namespace mln
