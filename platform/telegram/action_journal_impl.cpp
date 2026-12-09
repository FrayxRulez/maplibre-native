#include <mln/util/action_journal_impl.hpp>

namespace mln {
namespace util {

// For hosts that never enable the action journal in MapOptions: the engine links, nothing touches the file system.
ActionJournal::Impl::Impl(const Map& map_, const ActionJournalOptions& options_)
    : map(map_),
      options(options_) {}

ActionJournal::Impl::~Impl() = default;

std::string ActionJournal::Impl::getLogDirectory() const {
    return {};
}

std::vector<std::string> ActionJournal::Impl::getLogFiles() const {
    return {};
}

std::vector<std::string> ActionJournal::Impl::getLog() {
    return {};
}

void ActionJournal::Impl::clearLog() {}

void ActionJournal::Impl::onCameraWillChange(CameraChangeMode) {}

void ActionJournal::Impl::onCameraDidChange(CameraChangeMode) {}

void ActionJournal::Impl::onWillStartLoadingMap() {}

void ActionJournal::Impl::onDidFinishLoadingMap() {}

void ActionJournal::Impl::onDidFailLoadingMap(MapLoadError, const std::string&) {}

void ActionJournal::Impl::onDidFinishRenderingFrame(const RenderFrameStatus&) {}

void ActionJournal::Impl::onWillStartRenderingMap() {}

void ActionJournal::Impl::onDidFinishRenderingMap(RenderMode) {}

void ActionJournal::Impl::onDidFinishLoadingStyle() {}

void ActionJournal::Impl::onSourceChanged(style::Source&) {}

void ActionJournal::Impl::onDidBecomeIdle() {}

void ActionJournal::Impl::onStyleImageMissing(const std::string&) {}

void ActionJournal::Impl::onRegisterShaders(gfx::ShaderRegistry&) {}

void ActionJournal::Impl::onPreCompileShader(shaders::BuiltIn, gfx::Backend::Type, const std::string&) {}

void ActionJournal::Impl::onPostCompileShader(shaders::BuiltIn, gfx::Backend::Type, const std::string&) {}

void ActionJournal::Impl::onShaderCompileFailed(shaders::BuiltIn, gfx::Backend::Type, const std::string&) {}

void ActionJournal::Impl::onGlyphsLoaded(const FontStack&, const GlyphRange&) {}

void ActionJournal::Impl::onGlyphsError(const FontStack&, const GlyphRange&, std::exception_ptr) {}

void ActionJournal::Impl::onGlyphsRequested(const FontStack&, const GlyphRange&) {}

void ActionJournal::Impl::onTileAction(TileOperation, const OverscaledTileID&, const std::string&) {}

void ActionJournal::Impl::onSpriteLoaded(const std::optional<style::Sprite>&) {}

void ActionJournal::Impl::onSpriteError(const std::optional<style::Sprite>&, std::exception_ptr) {}

void ActionJournal::Impl::onSpriteRequested(const std::optional<style::Sprite>&) {}

void ActionJournal::Impl::onRenderError(std::exception_ptr) {}

void ActionJournal::Impl::onSymbolError(const std::string&) {}

void ActionJournal::Impl::onMapCreate() {}

void ActionJournal::Impl::onMapDestroy() {}

} // namespace util
} // namespace mln
