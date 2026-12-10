#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace mln {
namespace telegram {

/// The files of a release that the map reads in parts.
enum class MapFile : int32_t {
    /// A pack, named by its root's PMTiles tile id.
    Pack = 0,
    /// glyphs.zip.
    Glyphs = 1,
};

/// What a MapReader hands back: the bytes, or none and why not.
using MapReadDone = std::function<void(std::shared_ptr<const std::string> bytes, const std::string& error)>;

/// Reads part of a file of the release; `pack` is the root for MapFile::Pack and zero otherwise. It may answer on any
/// thread, but exactly once, and with fewer bytes than asked only where the range runs past the end of the file: a
/// pack's size is not in the index, so its first read asks for more than a small pack has.
using MapReader =
    std::function<void(MapFile file, uint64_t pack, uint64_t offset, uint32_t length, MapReadDone done)>;

/// One release of the map: the roots of its packs, from its index.bin, the size of its glyphs.zip and the host's
/// reader. A map reads from it when its address is in ResourceOptions::platformContext, which is the only way
/// FileSourceManager's global factories can tell one map's file sources from another's.
class MapRelease : public std::enable_shared_from_this<MapRelease> {
public:
    /// Throws std::runtime_error for an index it cannot read.
    MapRelease(const std::string& index, uint64_t glyphsSize, MapReader reader);

    /// The root of the pack holding a tile: the nearest of the tile and its ancestors that roots a pack. The packs of
    /// the relief have roots too, offset by a constant to keep them apart from the map's.
    std::optional<uint64_t> find(uint8_t z, uint32_t x, uint32_t y, bool relief = false) const;

    const uint64_t glyphsSize;
    const MapReader reader;

private:
    std::vector<uint64_t> roots;
};

/// Makes FileSourceManager serve packs:// tiles and glyphs:// ranges from a map's MapRelease, and keeps such a map out
/// of the ambient cache, since the reader's own store already holds the files. Maps without one keep the default
/// sources. Call it before the first map is created.
void registerReleaseFileSources();

} // namespace telegram
} // namespace mln
