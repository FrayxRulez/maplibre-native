#pragma once

// Reads packs from local files for the tools here, the way the app reads them from the channel.

#include "map_view.hpp"

#include <rapidjson/document.h>

#include <chrono>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>

namespace mapcontrol {

inline std::string readFile(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("Cannot open " + path);
    }
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

/// Serves packs from local files, the way the app serves them from the channel: the index names each pack by its
/// message, and the publisher's state maps every message back to the file it sent. Each read answers from a thread
/// of its own, after an optional delay, to stand in for a download.
inline PackReader localPacks(const std::string& directory, const std::string& statePath, int delayMs) {
    rapidjson::Document state;
    const auto text = readFile(statePath);
    state.Parse(text.data(), text.size());
    if (!state.IsObject()) {
        throw std::runtime_error(statePath + " is not the publisher's state");
    }
    auto files = std::make_shared<std::map<int64_t, std::string>>();
    // Not GetObject(), which windows.h renames.
    for (auto member = state.MemberBegin(); member != state.MemberEnd(); ++member) {
        (*files)[member->value["message"].GetInt64()] = directory + "\\" + member->name.GetString();
    }
    return [files, delayMs](int64_t pack, uint64_t offset, uint32_t length, PackReadDone done) {
        std::thread([files, delayMs, pack, offset, length, done = std::move(done)] {
            if (delayMs > 0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
            }
            const auto it = files->find(pack);
            if (it == files->end()) {
                done(nullptr, "No file for pack " + std::to_string(pack));
                return;
            }
            std::ifstream file(it->second, std::ios::binary);
            auto bytes = std::make_shared<std::string>(length, char{});
            file.seekg(static_cast<std::streamoff>(offset));
            file.read(bytes->data(), length);
            if (file.gcount() != static_cast<std::streamsize>(length)) {
                done(nullptr, "Short read from " + it->second);
                return;
            }
            done(std::move(bytes), {});
        }).detach();
    };
}

} // namespace mapcontrol
