#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

struct IDXGISwapChain1;

namespace mapcontrol {

/// What a PackReader hands back: the bytes, or none and why not.
using PackReadDone = std::function<void(std::shared_ptr<const std::string> bytes, const std::string& error)>;

/// Reads part of a pack, which the pack index names by an id of the host's choosing. It may answer on any thread, but
/// exactly once.
using PackReader = std::function<void(int64_t pack, uint64_t offset, uint32_t length, PackReadDone done)>;

/// Where the camera is: called once when it starts to move, and again with where it came to rest. Called on the map's
/// thread, which it must not block.
using CameraChanged = std::function<void(bool moving, double latitude, double longitude, double zoom)>;

struct MapViewOptions {
    std::string styleUrl;
    std::string cachePath;

    /// Root of asset:// URLs, for a style, glyphs and sprites that ship with the host.
    std::string assetPath;

    /// For a style whose tiles are pack://tiles/{z}/{x}/{y}: the pack index, as JSON, and how to read the packs it
    /// lists. Such a map keeps no tile cache of its own, since the reader's store already holds the packs.
    std::string packIndex;
    PackReader packReader;
    CameraChanged cameraChanged;
    double latitude = 0;
    double longitude = 0;
    double zoom = 0;

    // In DIPs.
    uint32_t width = 1;
    uint32_t height = 1;

    /// Physical pixels per DIP. MapLibre fixes it when the map is created, so a scale change needs a new view.
    float pixelRatio = 1;
};

/// A map that lives and renders on a thread of its own, into a composition swap chain. The host only places the swap
/// chain and forwards input: every method may be called from any thread, queues its work and returns at once.
class MapView {
public:
    /// Returns once the swap chain exists; the map loads and draws after that.
    explicit MapView(const MapViewOptions&);
    ~MapView();

    MapView(const MapView&) = delete;
    MapView& operator=(const MapView&) = delete;

    /// For ISwapChainPanelNative::SetSwapChain or a DirectComposition visual. It holds physical pixels, so a
    /// SwapChainPanel host scales it down by the pixel ratio.
    IDXGISwapChain1* swapChain() const;

    // Sizes and coordinates are in DIPs.
    void resize(uint32_t width, uint32_t height);
    void moveBy(double dx, double dy);
    void scaleBy(double scale, double x, double y, bool animated);

    /// Marks a drag or pinch, so labels and icons are filtered for motion until it ends.
    void setGestureInProgress(bool);

    /// A NaN zoom keeps the current one.
    void flyTo(double latitude, double longitude, double zoom, bool animated);

private:
    class Impl;
    const std::unique_ptr<Impl> impl;
};

} // namespace mapcontrol
