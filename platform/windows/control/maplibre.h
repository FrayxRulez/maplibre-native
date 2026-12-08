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
#define MLN_ABI_VERSION 2

typedef struct mln_view mln_view;
typedef struct mln_read mln_read;

/* Asks the host for part of a pack. It is called on the map's thread and must return at once; the host answers
   exactly once, on any thread, with mln_read_complete or mln_read_fail. */
typedef void(__stdcall* mln_read_fn)(void* context, int64_t pack, uint64_t offset, uint32_t length, mln_read* read);

/* Where the camera is: once when it starts to move, and again with where it came to rest. Called on the map's
   thread, which it must not block. */
typedef void(__stdcall* mln_camera_fn)(void* context, int32_t moving, double latitude, double longitude, double zoom);

/* Called once, on any thread, when nothing can call read or camera any more. */
typedef void(__stdcall* mln_release_fn)(void* context);

typedef struct mln_view_options {
    const char* style_url;
    const char* asset_path;

    /* The pack index as UTF-8 JSON, for a style whose tiles are pack://tiles/{z}/{x}/{y}. */
    const char* pack_index;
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
MLN_CAPI void __stdcall mln_view_set_gesture(mln_view* view, int32_t in_progress);

/* A NaN zoom keeps the current one. */
MLN_CAPI void __stdcall mln_view_fly_to(mln_view* view, double latitude, double longitude, double zoom, int32_t animated);

MLN_CAPI void __stdcall mln_read_complete(mln_read* read, const void* data, uint32_t length);
MLN_CAPI void __stdcall mln_read_fail(mln_read* read, const char* error);

#ifdef __cplusplus
}
#endif
