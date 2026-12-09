#include <mln/storage/file_source_manager.hpp>
#include <mln/storage/main_resource_loader.hpp>
#include <mln/storage/resource_options.hpp>

namespace mln {

/// For hosts that read all resources through registerReleaseFileSources() and build no HTTP source or offline database.
class TelegramFileSourceManagerImpl final : public FileSourceManager {
public:
    TelegramFileSourceManagerImpl() {
        registerFileSourceFactory(FileSourceType::ResourceLoader,
                                  [](const ResourceOptions& resourceOptions, const ClientOptions& clientOptions) {
                                      return std::make_unique<MainResourceLoader>(resourceOptions, clientOptions);
                                  });
    }
};

FileSourceManager* FileSourceManager::get() noexcept {
    static TelegramFileSourceManagerImpl instance;
    return &instance;
}

} // namespace mln
