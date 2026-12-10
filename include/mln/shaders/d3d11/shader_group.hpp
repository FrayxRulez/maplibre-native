#pragma once

#include <mln/d3d11/context.hpp>
#include <mln/gfx/shader_group.hpp>
#include <mln/shaders/d3d11/common.hpp>
#include <mln/shaders/d3d11/shader_program.hpp>
#include <mln/shaders/program_parameters.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/util/containers.hpp>
#include <mln/util/hash.hpp>
#include <mln/util/logging.hpp>

#include <string>

namespace mln {
namespace d3d11 {

class ShaderGroupBase : public gfx::ShaderGroup {
protected:
    ShaderGroupBase(const ProgramParameters& parameters_)
        : programParameters(parameters_) {}

    using DefinesMap = mln::unordered_map<std::string, std::string>;

    void addAdditionalDefines(const StringIDSetsPair& propertiesAsUniforms, DefinesMap& additionalDefines) {
        additionalDefines.reserve(propertiesAsUniforms.first.size());
        for (const auto name : propertiesAsUniforms.first) {
            // We expect the names to be prefixed by "a_", but we need just the base here.
            const auto* base = (name[0] == 'a' && name[1] == '_') ? &name[2] : name.data();
            additionalDefines.insert(std::make_pair(std::string(uniformPrefix) + base, std::string()));
        }
    }

    ProgramParameters programParameters;

private:
    static constexpr auto uniformPrefix = "HAS_UNIFORM_u_";
};

template <shaders::BuiltIn ShaderID>
class ShaderGroup final : public ShaderGroupBase {
public:
    ShaderGroup(const ProgramParameters& programParameters_)
        : ShaderGroupBase(programParameters_) {}
    ~ShaderGroup() noexcept override = default;

    gfx::ShaderPtr getOrCreateShader(gfx::Context& gfxContext,
                                     const StringIDSetsPair& propertiesAsUniforms,
                                     gfx::ProjectionVariant variant,
                                     std::string_view /*firstAttribName*/) override {
        using ShaderSource = shaders::ShaderSource<ShaderID, gfx::Backend::Type::D3D11>;
        constexpr auto& name = ShaderSource::name;

        std::size_t seed = 0;
        mln::util::hash_combine(seed, propertyHash(propertiesAsUniforms));
        mln::util::hash_combine(seed, programParameters.getDefinesHash());
        mln::util::hash_combine(seed, static_cast<uint8_t>(variant));
        const std::string shaderName = getShaderName(name, seed);

        auto shader = get<d3d11::ShaderProgram>(shaderName);
        if (!shader) {
            DefinesMap additionalDefines;
            addAdditionalDefines(propertiesAsUniforms, additionalDefines);
            if (variant == gfx::ProjectionVariant::Globe) {
                additionalDefines.emplace(globeDefine, std::string());
            }

            auto& context = static_cast<Context&>(gfxContext);
            const auto shaderSource = shaders::d3d11Prelude() + ShaderSource::prelude + ShaderSource::source;
            shader = context.createProgram(ShaderID, shaderName, shaderSource, programParameters, additionalDefines);
            if (!shader || !registerShader(shader, shaderName)) {
                Log::Error(Event::Shader, "Failed to register " + shaderName + " with shader group!");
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
        }
        return shader;
    }
};

} // namespace d3d11
} // namespace mln
