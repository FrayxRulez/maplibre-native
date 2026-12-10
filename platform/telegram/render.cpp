// Renders one view to a PNG through the pack source, the way the control reads a release, without a window.
// mbgl-telegram-render release_dir style.json lon lat zoom out.png [delay_ms [pitch [bearing [space]]]]

#include "local_release.hpp"
#include "release_source.hpp"

#include <mln/gfx/headless_frontend.hpp>
#include <mln/map/camera.hpp>
#include <mln/map/map.hpp>
#include <mln/map/map_observer.hpp>
#include <mln/map/map_options.hpp>
#include <mln/storage/resource_options.hpp>
#include <mln/style/style.hpp>
#include <mln/util/image.hpp>
#include <mln/util/run_loop.hpp>

#include <algorithm>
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
    if (argc < 7) {
        std::fprintf(stderr, "mbgl-telegram-render release_dir style.json lon lat zoom out.png [delay_ms [pitch [bearing [space]]]]\n");
        return 2;
    }
    try {
        mln::util::RunLoop loop;
        mln::telegram::registerReleaseFileSources();
        auto local = mln::telegram::localRelease(argv[1], argc > 7 ? std::atoi(argv[7]) : 0);
        // Every read and its answer, so a request that never completes shows.
        auto logged = [reader = local.reader](mln::telegram::MapFile file,
                                              uint64_t pack,
                                              uint64_t offset,
                                              uint32_t length,
                                              mln::telegram::MapReadDone done) {
            const char* name = file == mln::telegram::MapFile::Glyphs ? "glyphs" : "pack";
            std::fprintf(stderr, "read %s %llu @%llu +%u\n", name, pack, offset, length);
            reader(file,
                   pack,
                   offset,
                   length,
                   [=](std::shared_ptr<const std::string> bytes, const std::string& error) {
                       if (bytes) {
                           std::fprintf(stderr, "  %s %llu @%llu: %zu bytes\n", name, pack, offset, bytes->size());
                       } else {
                           std::fprintf(stderr, "  %s %llu @%llu: %s\n", name, pack, offset, error.c_str());
                       }
                       done(std::move(bytes), error);
                   });
        };
        auto release = std::make_shared<mln::telegram::MapRelease>(local.index, local.glyphsSize, logged);
        Observer observer;

        mln::HeadlessFrontend frontend({800, 600}, 1.0f);
        mln::ResourceOptions resourceOptions;
        resourceOptions.withPlatformContext(release.get());
        mln::Map map(frontend,
                     observer,
                     mln::MapOptions().withMapMode(mln::MapMode::Static).withSize(frontend.getSize()),
                     resourceOptions);
        map.getStyle().loadJSON(mln::telegram::readFile(argv[2]));
        map.jumpTo(mln::CameraOptions()
                       .withCenter(mln::LatLng{std::atof(argv[4]), std::atof(argv[3])})
                       .withZoom(std::atof(argv[5]))
                       .withPitch(argc > 8 ? std::atof(argv[8]) : 0.0)
                       .withBearing(argc > 9 ? std::atof(argv[9]) : 0.0));
        auto image = frontend.render(map).image;
        // The map is transparent around the globe, where its glow only adds light: put it over a color, as the app does.
        const auto space = std::strtoul(argc > 10 ? argv[10] : "000000", nullptr, 16);
        for (size_t i = 0; i < image.bytes(); i += 4) {
            const int through = 255 - image.data[i + 3];
            for (int c = 0; c < 3; ++c) {
                const int behind = static_cast<int>(space >> (16 - 8 * c) & 0xFF);
                image.data[i + c] = static_cast<uint8_t>(std::min(255, image.data[i + c] + behind * through / 255));
            }
            image.data[i + 3] = 255;
        }
        std::ofstream(argv[6], std::ios::binary) << mln::encodePNG(image);
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
