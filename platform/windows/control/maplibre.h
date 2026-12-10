#pragma once

/* The map view as a plain C ABI, so a host built with another toolset or loading the library on demand needs nothing
   from it but these functions. No function lets an exception out, and none blocks on the map's thread. */

#include <stdint.h>

#ifdef MLN_CAPI_EXPORTS
#define MLN_CAPI __declspec(dllexport)
#else
#define MLN_CAPI __declspec(dllimport)
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Bumped whenever a signature or the options layout changes, so a host can refuse a library it was not built for. */
#define MLN_ABI_VERSION 4

typedef struct mln_view mln_view;
typedef struct mln_read mln_read;

/* The files of a release the map reads in parts. */
#define MLN_FILE_PACK 0   /* a pack, named by its root's PMTiles tile id */
#define MLN_FILE_GLYPHS 1 /* glyphs.zip; pack is zero */

/* Asks the host for part of a file of the release. It is called on the map's thread and must return at once; the host
   answers exactly once, on any thread, with mln_read_complete or mln_read_fail. It answers with fewer bytes than asked
   only where the range runs past the end of the file: a pack's size is not in the index, so the first read of a pack
   asks for more than a small one has. */
typedef void(__stdcall* mln_read_fn)(
    void* context, int32_t file, uint64_t pack, uint64_t offset, uint32_t length, mln_read* read);

/* Where the camera is: once when it starts to move, and again with where it came to rest. Called on the map's
   thread, which it must not block. */
typedef void(__stdcall* mln_camera_fn)(void* context, int32_t moving, double latitude, double longitude, double zoom);

/* Called once, on any thread, when nothing can call read or camera any more. */
typedef void(__stdcall* mln_release_fn)(void* context);

typedef struct mln_view_options {
    /* The style as UTF-8 JSON, which wins over style_url when both are set. */
    const char* style_json;
    const char* style_url;
    const char* asset_path;

    /* For a style whose tiles are packs://{z}/{x}/{y} and whose glyphs are glyphs://{fontstack}/{range}.pbf: the
       release's index.bin, the size of its glyphs.zip, and read for both. */
    const void* index;
    uint32_t index_size;
    uint64_t glyphs_size;
    mln_read_fn read;
    mln_camera_fn camera;
    mln_release_fn release;
    void* context;

    double latitude;
    double longitude;
    double zoom;

    /* In DIPs. */
    uint32_t width;
    uint32_t height;

    /* Physical pixels per DIP, fixed for the life of the view. */
    float pixel_ratio;
} mln_view_options;

MLN_CAPI uint32_t __stdcall mln_abi_version(void);

/* Null on failure, with the reason in error. When it fails, release has already been called. */
MLN_CAPI mln_view* __stdcall mln_view_create(const mln_view_options* options, char* error, uint32_t error_capacity);
MLN_CAPI void __stdcall mln_view_destroy(mln_view* view);

/* An IDXGISwapChain1 the view keeps; the caller adds a reference of its own if it holds on to it. */
MLN_CAPI void* __stdcall mln_view_swap_chain(mln_view* view);

/* Sizes and coordinates in DIPs. */
MLN_CAPI void __stdcall mln_view_resize(mln_view* view, uint32_t width, uint32_t height);
MLN_CAPI void __stdcall mln_view_move_by(mln_view* view, double dx, double dy);
MLN_CAPI void __stdcall mln_view_scale_by(mln_view* view, double scale, double x, double y, int32_t animated);
/* Turns the map around its center and tilts it, in degrees. */
MLN_CAPI void __stdcall mln_view_tilt_by(mln_view* view, double bearing, double pitch);
MLN_CAPI void __stdcall mln_view_set_gesture(mln_view* view, int32_t in_progress);

/* A NaN zoom keeps the current one. */
MLN_CAPI void __stdcall mln_view_fly_to(mln_view* view, double latitude, double longitude, double zoom, int32_t animated);

MLN_CAPI void __stdcall mln_read_complete(mln_read* read, const void* data, uint32_t length);
MLN_CAPI void __stdcall mln_read_fail(mln_read* read, const char* error);

#ifdef __cplusplus
}
#endif
