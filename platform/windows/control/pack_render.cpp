// Renders one view to a PNG through the pack source, the way the control reads tiles, without a window.
// pack-render index.json state.json packs_dir assets_dir lon lat zoom out.png [delay_ms]

#include "local_packs.hpp"
#include "pack_source.hpp"

#include <mln/gfx/headless_frontend.hpp>
#include <mln/map/camera.hpp>
#include <mln/map/map.hpp>
#include <mln/map/map_observer.hpp>
#include <mln/map/map_options.hpp>
#include <mln/storage/resource_options.hpp>
#include <mln/style/style.hpp>
#include <mln/util/image.hpp>
#include <mln/util/run_loop.hpp>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>

namespace {

struct Observer : mln::MapObserver {
    void onDidFinishLoadingStyle() override { std::fprintf(stderr, "style loaded\n"); }
    void onDidFailLoadingMap(mln::MapLoadError, const std::string& message) override {
        std::fprintf(stderr, "map failed: %s\n", message.c_str());
    }
};

} // namespace

int main(int argc, char* argv[]) {
    if (argc < 9) {
        std::fprintf(stderr, "pack-render index.json state.json packs_dir assets_dir lon lat zoom out.png [delay_ms]\n");
        return 2;
    }
    try {
        mln::util::RunLoop loop;
        mapcontrol::registerPackFileSources();
        auto reader = mapcontrol::localPacks(argv[3], argv[2], argc > 9 ? std::atoi(argv[9]) : 0);
        // Every read and its answer, so a request that never completes shows.
        auto logged = [reader](int64_t pack, uint64_t offset, uint32_t length, mapcontrol::PackReadDone done) {
            std::fprintf(stderr, "read %lld @%llu +%u\n", pack, offset, length);
            reader(pack, offset, length, [=](std::shared_ptr<const std::string> bytes, const std::string& error) {
                std::fprintf(stderr, "  %lld @%llu: %s\n", pack, offset, bytes ? "ok" : error.c_str());
                done(std::move(bytes), error);
            });
        };
        auto packs = std::make_shared<mapcontrol::PackSet>(mapcontrol::readFile(argv[1]), logged);
        Observer observer;

        mln::HeadlessFrontend frontend({800, 600}, 1.0f);
        mln::ResourceOptions resourceOptions;
        resourceOptions.withAssetPath(argv[4]).withPlatformContext(packs.get());
        mln::Map map(frontend,
                     observer,
                     mln::MapOptions().withMapMode(mln::MapMode::Static).withSize(frontend.getSize()),
                     resourceOptions);
        map.getStyle().loadURL("asset://style.json");
        map.jumpTo(mln::CameraOptions()
                       .withCenter(mln::LatLng{std::atof(argv[6]), std::atof(argv[5])})
                       .withZoom(std::atof(argv[7])));
        std::ofstream(argv[8], std::ios::binary) << mln::encodePNG(frontend.render(map).image);
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
