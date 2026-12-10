#pragma once

#include <mln/gfx/shader_group.hpp>
#include <mln/qrhi/context.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/shaders/qrhi/shader_program.hpp>
#include <mln/util/hash.hpp>
#include <mln/util/logging.hpp>

#include <cstdint>
#include <memory>
#include <string>

namespace mln {
namespace qrhi {

template <shaders::BuiltIn ShaderID>
class ShaderGroup final : public gfx::ShaderGroup {
public:
    ShaderGroup() = default;
    ~ShaderGroup() noexcept override = default;

    gfx::ShaderPtr getOrCreateShader(gfx::Context& gfxContext,
                                     const StringIDSetsPair& propertiesAsUniforms,
                                     gfx::ProjectionVariant,
                                     std::string_view /*firstAttribName*/) override {
        using ShaderSource = shaders::ShaderSource<ShaderID, gfx::Backend::Type::QRhi>;
        const std::string shaderName = getShaderName(ShaderSource::name, propertyHash(propertiesAsUniforms));

        auto shader = get<ShaderProgram>(shaderName);
        if (shader) {
            return shader;
        }
        auto& context = static_cast<Context&>(gfxContext);
        if (!stages) {
            stages = loadProgramStages(
                context, ShaderSource::stem, ShaderSource::uniformBlocks, ShaderSource::textures.size());
            if (!stages) {
                return nullptr;
            }
        }
        uint32_t uniformMask = 0;
        for (const auto& attrib : ShaderSource::attributes) {
            if (propertiesAsUniforms.second.count(attrib.id)) {
                uniformMask |= uint32_t(1) << attrib.index;
            }
        }
        shader = std::make_shared<ShaderProgram>(context, shaderName, stages, uniformMask);
        if (!shader->getVariantBuffer()) {
            return nullptr;
        }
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
        return shader;
    }

private:
    std::shared_ptr<const ProgramStages> stages;
};

} // namespace qrhi
} // namespace mln
