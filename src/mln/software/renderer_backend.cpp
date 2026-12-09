#include <mln/software/renderer_backend.hpp>

#include <mln/software/context.hpp>
#include <mln/gfx/shader_registry.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/shaders/software/background.hpp>
#include <mln/shaders/software/circle.hpp>
#include <mln/shaders/software/clipping_mask.hpp>
#include <mln/shaders/software/fill.hpp>
#include <mln/shaders/software/line.hpp>
#include <mln/shaders/software/shader_group.hpp>
#include <mln/shaders/software/symbol.hpp>

#include <initializer_list>
#include <memory>
#include <stdexcept>
#include <string>

namespace mln {
namespace software {

RendererBackend::RendererBackend(const gfx::ContextMode contextMode_)
    : gfx::RendererBackend(contextMode_) {}

RendererBackend::~RendererBackend() = default;

std::unique_ptr<gfx::Context> RendererBackend::createContext() {
    return std::make_unique<software::Context>(*this);
}

namespace {

template <shaders::BuiltIn... ShaderID>
void registerTypes(gfx::ShaderRegistry& registry) {
    (
        [&]() {
            using namespace std::string_literals;
            using ShaderClass = shaders::ShaderSource<ShaderID, gfx::Backend::Type::Software>;
            auto group = std::make_shared<ShaderGroup<ShaderID>>();
            if (!registry.registerShaderGroup(std::move(group), ShaderClass::name)) {
                throw std::runtime_error("Failed to register "s + ShaderClass::name + " with shader registry!");
            }
        }(),
        ...);
}

// Fill and symbol layers need these groups to draw; yielding no shader skips only patterns, icons and debug boxes.
class UnportedShaderGroup final : public gfx::ShaderGroup {};

void registerUnported(gfx::ShaderRegistry& registry, std::initializer_list<const char*> names) {
    using namespace std::string_literals;
    for (const auto* name : names) {
        if (!registry.registerShaderGroup(std::make_shared<UnportedShaderGroup>(), name)) {
            throw std::runtime_error("Failed to register "s + name + " with shader registry!");
        }
    }
}

} // namespace

void RendererBackend::initShaders(gfx::ShaderRegistry& shaders, const ProgramParameters&) {
    registerTypes<shaders::BuiltIn::BackgroundShader,
                  shaders::BuiltIn::ClippingMaskProgram,
                  shaders::BuiltIn::CircleShader,
                  shaders::BuiltIn::FillShader,
                  shaders::BuiltIn::FillOutlineShader,
                  shaders::BuiltIn::LineShader,
                  shaders::BuiltIn::LineSDFShader,
                  shaders::BuiltIn::SymbolSDFShader>(shaders);
    registerUnported(shaders,
                     {"FillPatternShader",
                      "FillOutlinePatternShader",
                      "SymbolIconShader",
                      "SymbolTextAndIconShader",
                      "CollisionBoxShader",
                      "CollisionCircleShader"});
}

} // namespace software
} // namespace mln
