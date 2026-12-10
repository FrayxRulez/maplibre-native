#include "maplibre.h"
#include "map_view.hpp"

#include <cstring>
#include <exception>
#include <memory>
#include <string>

struct mln_view {
    mapcontrol::MapView view;

    explicit mln_view(const mapcontrol::MapViewOptions& options)
        : view(options) {}
};

struct mln_read {
    mln::telegram::MapReadDone done;
};

namespace {

// Owns the host's context, which the reader's copies share; the last one to go releases it.
struct HostContext {
    void* const context;
    const mln_release_fn release;

    HostContext(void* context_, mln_release_fn release_)
        : context(context_),
          release(release_) {}

    // A copy would release the host's context twice.
    HostContext(const HostContext&) = delete;
    HostContext& operator=(const HostContext&) = delete;

    ~HostContext() {
        if (release) {
            release(context);
        }
    }
};

void copyError(const char* what, char* error, uint32_t capacity) {
    if (error && capacity) {
        strncpy_s(error, capacity, what, _TRUNCATE);
    }
}

} // namespace

extern "C" {

uint32_t __stdcall mln_abi_version(void) {
    return MLN_ABI_VERSION;
}

mln_view* __stdcall mln_view_create(const mln_view_options* options, char* error, uint32_t error_capacity) {
    if (!options) {
        copyError("no options", error, error_capacity);
        return nullptr;
    }

    std::shared_ptr<HostContext> host;
    try {
        host = std::make_shared<HostContext>(options->context, options->release);
    } catch (...) {
        if (options->release) {
            options->release(options->context);
        }
        copyError("out of memory", error, error_capacity);
        return nullptr;
    }

    try {
        mapcontrol::MapViewOptions settings;
        settings.styleJson = options->style_json ? options->style_json : "";
        settings.styleUrl = options->style_url ? options->style_url : "";
        settings.assetPath = options->asset_path ? options->asset_path : "";
        settings.latitude = options->latitude;
        settings.longitude = options->longitude;
        settings.zoom = options->zoom;
        settings.width = options->width;
        settings.height = options->height;
        settings.pixelRatio = options->pixel_ratio > 0 ? options->pixel_ratio : 1;

        if (options->read && options->index) {
            settings.index.assign(static_cast<const char*>(options->index), options->index_size);
            settings.glyphsSize = options->glyphs_size;
            settings.reader = [host, read = options->read](mln::telegram::MapFile file,
                                                           uint64_t pack,
                                                           uint64_t offset,
                                                           uint32_t length,
                                                           mln::telegram::MapReadDone done) {
                auto request = std::make_unique<mln_read>(mln_read{std::move(done)});
                read(host->context, static_cast<int32_t>(file), pack, offset, length, request.release());
            };
        }

        if (options->camera) {
            settings.cameraChanged = [host, camera = options->camera](
                                         bool moving, double latitude, double longitude, double zoom) {
                camera(host->context, moving ? 1 : 0, latitude, longitude, zoom);
            };
        }

        host.reset();
        return new mln_view(settings);
    } catch (const std::exception& e) {
        copyError(e.what(), error, error_capacity);
    } catch (...) {
        copyError("unknown error", error, error_capacity);
    }
    return nullptr;
}

void __stdcall mln_view_destroy(mln_view* view) {
    try {
        delete view;
    } catch (...) {
    }
}

void* __stdcall mln_view_swap_chain(mln_view* view) {
    return view ? view->view.swapChain() : nullptr;
}

void __stdcall mln_view_resize(mln_view* view, uint32_t width, uint32_t height) {
    try {
        view->view.resize(width, height);
    } catch (...) {
    }
}

void __stdcall mln_view_move_by(mln_view* view, double dx, double dy) {
    try {
        view->view.moveBy(dx, dy);
    } catch (...) {
    }
}

void __stdcall mln_view_scale_by(mln_view* view, double scale, double x, double y, int32_t animated) {
    try {
        view->view.scaleBy(scale, x, y, animated != 0);
    } catch (...) {
    }
}

void __stdcall mln_view_tilt_by(mln_view* view, double bearing, double pitch) {
    try {
        view->view.tiltBy(bearing, pitch);
    } catch (...) {
    }
}

void __stdcall mln_view_set_gesture(mln_view* view, int32_t in_progress) {
    try {
        view->view.setGestureInProgress(in_progress != 0);
    } catch (...) {
    }
}

void __stdcall mln_view_fly_to(mln_view* view, double latitude, double longitude, double zoom, int32_t animated) {
    try {
        view->view.flyTo(latitude, longitude, zoom, animated != 0);
    } catch (...) {
    }
}

void __stdcall mln_read_complete(mln_read* read, const void* data, uint32_t length) {
    std::unique_ptr<mln_read> owned(read);
    try {
        owned->done(std::make_shared<const std::string>(static_cast<const char*>(data), length), {});
    } catch (...) {
    }
}

void __stdcall mln_read_fail(mln_read* read, const char* error) {
    std::unique_ptr<mln_read> owned(read);
    try {
        owned->done(nullptr, error ? error : "read failed");
    } catch (...) {
    }
}

} // extern "C"
