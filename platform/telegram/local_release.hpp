#pragma once

// Reads a release from a local folder for the tools here, the way the app reads it from Telegram.

#include "release_source.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>

namespace mln {
namespace telegram {

inline std::string readFile(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("Cannot open " + path);
    }
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

/// The folder a release was built into: index.bin, glyphs.zip and packs/<root>.pmtiles.
struct LocalRelease {
    std::string index;
    uint64_t glyphsSize = 0;
    MapReader reader;
};

/// Each read answers from a thread of its own, after an optional delay, to stand in for a download, and runs short at
/// the end of a file as the host's reads do.
inline LocalRelease localRelease(const std::string& directory, int delayMs) {
    LocalRelease release;
    const std::filesystem::path root(directory);
    release.index = readFile((root / "index.bin").string());
    release.glyphsSize = std::filesystem::file_size(root / "glyphs.zip");
    release.reader = [root, delayMs](
                         MapFile kind, uint64_t pack, uint64_t offset, uint32_t length, MapReadDone done) {
        std::thread([root, delayMs, kind, pack, offset, length, done = std::move(done)] {
            if (delayMs > 0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
            }
            const auto path = (kind == MapFile::Glyphs ? root / "glyphs.zip"
                                                       : root / "packs" / (std::to_string(pack) + ".pmtiles"))
                                  .string();
            std::ifstream file(path, std::ios::binary);
            if (!file) {
                done(nullptr, "Cannot open " + path);
                return;
            }
            auto bytes = std::make_shared<std::string>(length, char{});
            file.seekg(static_cast<std::streamoff>(offset));
            file.read(bytes->data(), length);
            bytes->resize(static_cast<size_t>(file.gcount()));
            done(std::move(bytes), {});
        }).detach();
    };
    return release;
}

} // namespace telegram
} // namespace mln
