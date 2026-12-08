#pragma once

#include "map_view.hpp"

#include <cstdint>
#include <map>
#include <memory>
#include <string>

namespace mapcontrol {

/// The packs one map reads its tiles from: the index and the host's reader. Its address goes in
/// ResourceOptions::platformContext, which is the only way FileSourceManager's global factories can tell one map's file
/// sources from another's.
class PackSet : public std::enable_shared_from_this<PackSet> {
public:
    struct Pack {
        int64_t id;
        uint64_t size;
    };

    /// Throws std::runtime_error for an index it cannot read.
    PackSet(const std::string& index, PackReader reader);

    /// The pack holding a tile: the nearest of the tile and its ancestors that roots a pack.
    const Pack* find(uint8_t z, uint32_t x, uint32_t y) const;

    uint8_t maxZoom() const { return maxZoom_; }

    const PackReader reader;

private:
    std::map<uint64_t, Pack> packs;
    uint8_t maxZoom_ = 0;
};

/// Makes FileSourceManager serve pack:// URLs from a map's PackSet, and keeps such a map out of the ambient cache,
/// since the reader's own store already holds the packs. Maps without a PackSet keep the default sources.
void registerPackFileSources();

} // namespace mapcontrol
