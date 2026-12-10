#include <mln/qrhi/renderer_backend.hpp>

#include <mln/qrhi/context.hpp>
#include <mln/gfx/shader_registry.hpp>
#include <mln/shaders/qrhi/shader_group.hpp>
#include <mln/shaders/qrhi/shader_source.hpp>

#include <initializer_list>
#include <memory>
#include <stdexcept>
#include <string>

namespace mln {
namespace qrhi {

RendererBackend::RendererBackend(std::unique_ptr<QRhi> rhi_)
    : gfx::RendererBackend(gfx::ContextMode::Unique),
      rhi(std::move(rhi_)) {}

RendererBackend::~RendererBackend() = default;

std::unique_ptr<gfx::Context> RendererBackend::createContext() {
    return std::make_unique<qrhi::Context>(*this);
}

namespace {

template <shaders::BuiltIn... ShaderID>
void registerTypes(gfx::ShaderRegistry& registry) {
    (
        [&]() {
            using namespace std::string_literals;
            using ShaderClass = shaders::ShaderSource<ShaderID, gfx::Backend::Type::QRhi>;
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

void RendererBackend::fail(std::string reason) {
    if (!failure) {
        failure = std::move(reason);
    }
}

} // namespace qrhi
} // namespace mln
