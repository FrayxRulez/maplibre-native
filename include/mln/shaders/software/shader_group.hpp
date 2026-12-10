#pragma once

#include <mln/gfx/shader_group.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/shaders/software/shader_program.hpp>
#include <mln/util/hash.hpp>
#include <mln/util/logging.hpp>

#include <memory>
#include <string>

namespace mln {
namespace software {

/// The variants of a program, one per set of properties passed as uniforms. A variant reads every attribute of
/// `ShaderSource::attributes` except those properties, and its drawables build their attribute bindings from it.
template <shaders::BuiltIn ShaderID>
class ShaderGroup final : public gfx::ShaderGroup {
public:
    ShaderGroup() = default;
    ~ShaderGroup() noexcept override = default;

    gfx::ShaderPtr getOrCreateShader(gfx::Context&,
                                     const StringIDSetsPair& propertiesAsUniforms,
                                     gfx::ProjectionVariant,
                                     std::string_view /*firstAttribName*/) override {
        using ShaderSource = shaders::ShaderSource<ShaderID, gfx::Backend::Type::Software>;
        const std::string shaderName = getShaderName(ShaderSource::name, propertyHash(propertiesAsUniforms));

        auto shader = get<ShaderProgram>(shaderName);
        if (!shader) {
            shader = std::make_shared<ShaderProgram>(shaderName, ShaderSource::program);
            for (const auto& attrib : ShaderSource::attributes) {
                if (!propertiesAsUniforms.second.count(attrib.id)) {
                    shader->initVertexAttribute(attrib);
                }
            }
            for (const auto& texture : ShaderSource::textures) {
                shader->initTexture(texture);
            }
            if (!registerShader(shader, shaderName)) {
                Log::Error(Event::Shader, "Failed to register " + shaderName + " with shader group!");
                return nullptr;
            }
        }
        return shader;
    }
};

} // namespace software
} // namespace mln
