#include "pack_source.hpp"

#include <mln/actor/scheduler.hpp>
#include <mln/storage/database_file_source.hpp>
#include <mln/storage/file_source.hpp>
#include <mln/storage/file_source_manager.hpp>
#include <mln/storage/online_file_source.hpp>
#include <mln/storage/resource.hpp>
#include <mln/storage/resource_options.hpp>
#include <mln/storage/response.hpp>
#include <mln/util/async_request.hpp>
#include <mln/util/client_options.hpp>
#include <mln/util/compression.hpp>

#include <pmtiles.hpp>
#include <rapidjson/document.h>

#include <algorithm>
#include <functional>
#include <mutex>
#include <stdexcept>
#include <utility>
#include <vector>

namespace mapcontrol {

namespace {

constexpr const char* scheme = "pack://";

// The spec keeps the header and the root directory within the first 16 KiB.
constexpr uint64_t rootSpan = 16384;

uint64_t key(uint32_t z, uint32_t x, uint32_t y) {
    return (static_cast<uint64_t>(z) << 58) | (static_cast<uint64_t>(x) << 29) | y;
}

} // namespace

PackSet::PackSet(const std::string& index, PackReader reader_)
    : reader(std::move(reader_)) {
    rapidjson::Document document;
    document.Parse(index.data(), index.size());
    if (document.HasParseError() || !document.IsObject() || !document.HasMember("packs") ||
        !document["packs"].IsArray()) {
        throw std::runtime_error("The pack index is not one");
    }
    if (document.HasMember("maxzoom") && document["maxzoom"].IsUint()) {
        maxZoom_ = static_cast<uint8_t>(document["maxzoom"].GetUint());
    }
    for (const auto& pack : document["packs"].GetArray()) {
        if (!pack.IsObject() || !pack.HasMember("z") || !pack.HasMember("x") || !pack.HasMember("y") ||
            !pack.HasMember("message") || !pack.HasMember("size")) {
            throw std::runtime_error("The pack index lists a pack without its place, id or size");
        }
        packs[key(pack["z"].GetUint(), pack["x"].GetUint(), pack["y"].GetUint())] = {pack["message"].GetInt64(),
                                                                                    pack["size"].GetUint64()};
    }
    if (packs.empty()) {
        throw std::runtime_error("The pack index lists no packs");
    }
}

const PackSet::Pack* PackSet::find(uint8_t z, uint32_t x, uint32_t y) const {
    for (;; --z, x >>= 1, y >>= 1) {
        if (auto it = packs.find(key(z, x, y)); it != packs.end()) {
            return &it->second;
        }
        if (z == 0) {
            return nullptr;
        }
    }
}

namespace {

using Entry = pmtiles::entryv3;
using Directory = std::vector<Entry>;

/// Serves pack:// tiles. Lives on the resource loader's thread, as does all its state: the reader answers on any thread
/// and every answer is brought back here before it is used.
class PackFileSource final : public mln::FileSource {
public:
    PackFileSource(std::shared_ptr<PackSet> packs_,
                   const mln::ResourceOptions& resourceOptions_,
                   const mln::ClientOptions& clientOptions_)
        : packs(std::move(packs_)),
          resourceOptions(resourceOptions_.clone()),
          clientOptions(clientOptions_.clone()) {}

    bool canRequest(const mln::Resource& resource) const override { return resource.url.rfind(scheme, 0) == 0; }

    std::unique_ptr<mln::AsyncRequest> request(const mln::Resource& resource, Callback callback) override {
        auto request = std::make_unique<Request>();
        auto cancelled = request->cancelled;
        // Never answered from inside request(): the loader stores the returned request only after this returns.
        auto respond = [cancelled, callback = std::move(callback)](mln::Response response) {
            if (!*cancelled) {
                callback(response);
            }
        };

        // A tile is first asked of the cache alone, then of the network. The packs are not a cache, so the first gets the
        // miss a cache would answer; answered with the tile, every tile would be read twice.
        if (!resource.hasLoadingMethod(mln::Resource::LoadingMethod::Network)) {
            later([respond] {
                mln::Response response;
                response.noContent = true;
                response.error = std::make_unique<mln::Response::Error>(mln::Response::Error::Reason::NotFound);
                respond(response);
            });
            return request;
        }

        const PackSet::Pack* pack = nullptr;
        if (resource.tileData && resource.tileData->z >= 0 && resource.tileData->z <= packs->maxZoom()) {
            pack = packs->find(static_cast<uint8_t>(resource.tileData->z),
                               static_cast<uint32_t>(resource.tileData->x),
                               static_cast<uint32_t>(resource.tileData->y));
        }
        if (!pack) {
            later([respond] {
                mln::Response response;
                response.noContent = true;
                respond(response);
            });
            return request;
        }

        const auto& tile = *resource.tileData;
        const uint64_t tileId = pmtiles::zxy_to_tileid(
            static_cast<uint8_t>(tile.z), static_cast<uint32_t>(tile.x), static_cast<uint32_t>(tile.y));
        locate(*pack, tileId, 0, [self = alive(), this, pack = *pack, respond](Entry entry, const std::string& error) {
            if (self.expired()) {
                return;
            }
            if (!error.empty()) {
                respond(failure(error));
                return;
            }
            if (entry.length == 0) {
                mln::Response response;
                response.noContent = true;
                respond(response);
                return;
            }
            const auto& header = states[pack.id].header;
            read(pack,
                         header.tile_data_offset + entry.offset,
                         entry.length,
                         [gzip = header.tile_compression == pmtiles::COMPRESSION_GZIP, respond](
                             std::shared_ptr<const std::string> bytes, const std::string& error) {
                             if (!bytes) {
                                 respond(failure(error));
                                 return;
                             }
                             mln::Response response;
                             try {
                                 response.data = gzip ? std::make_shared<const std::string>(mln::util::decompress(*bytes))
                                                      : std::move(bytes);
                             } catch (const std::exception& e) {
                                 response.error = std::make_unique<mln::Response::Error>(
                                     mln::Response::Error::Reason::Other, e.what());
                             }
                             respond(response);
                         });
        });
        return request;
    }

    void setResourceOptions(mln::ResourceOptions options) override { resourceOptions = std::move(options); }
    mln::ResourceOptions getResourceOptions() override { return resourceOptions.clone(); }
    void setClientOptions(mln::ClientOptions options) override { clientOptions = std::move(options); }
    mln::ClientOptions getClientOptions() override { return clientOptions.clone(); }

private:
    struct Request final : mln::AsyncRequest {
        std::shared_ptr<bool> cancelled = std::make_shared<bool>(false);
        ~Request() override { *cancelled = true; }
    };

    using Read = std::function<void(std::shared_ptr<const std::string>, const std::string&)>;
    using Done = std::function<void(const std::string& error)>;
    using Located = std::function<void(Entry, const std::string& error)>;

    struct PackState {
        bool rootLoaded = false;
        pmtiles::headerv3 header{};
        Directory root;
        std::map<uint64_t, Directory> leaves;
        // Callers waiting for a directory that is being read, by its offset; zero is the root.
        std::map<uint64_t, std::vector<Done>> waiting;
    };

    /// Connection, so that MapLibre retries the tile: a read fails when a download does, which may not last.
    static mln::Response failure(const std::string& error) {
        mln::Response response;
        response.error = std::make_unique<mln::Response::Error>(mln::Response::Error::Reason::Connection, error);
        return response;
    }

    static void later(std::function<void()> task) { mln::Scheduler::GetCurrent()->schedule(std::move(task)); }

    void read(const PackSet::Pack& pack, uint64_t offset, uint32_t length, Read then) {
        struct Result {
            std::shared_ptr<const std::string> bytes;
            std::string error;
        };
        auto result = std::make_shared<Result>();
        // Dropped, not run, if this thread's loop is gone by the time the reader answers.
        auto back = mln::Scheduler::GetCurrent()->bindOnce(
            [result, then = std::move(then)] { then(std::move(result->bytes), result->error); });
        packs->reader(pack.id,
                      offset,
                      length,
                      [result, back = std::move(back)](std::shared_ptr<const std::string> bytes,
                                                       const std::string& error) mutable {
                          result->error = bytes || !error.empty() ? error : "The pack reader returned nothing";
                          result->bytes = std::move(bytes);
                          back();
                      });
    }

    /// Finds the entry for a tile, reading the directories on its way that it has not read yet.
    void locate(const PackSet::Pack& pack, uint64_t tileId, int depth, Located then) {
        load(pack, 0, 0, [self = alive(), this, pack, tileId, depth, then](const std::string& error) {
            if (self.expired()) {
                return;
            }
            if (!error.empty()) {
                then({}, error);
                return;
            }
            search(pack, states[pack.id].root, tileId, depth, then);
        });
    }

    void search(const PackSet::Pack& pack, const Directory& directory, uint64_t tileId, int depth, Located then) {
        const Entry entry = pmtiles::find_tile(directory, tileId);
        if (entry.length == 0 || entry.run_length > 0) {
            then(entry, {});
            return;
        }
        // A run length of zero points at a leaf directory. The spec allows three levels of them.
        if (depth >= 3) {
            then({}, "The pack's directories nest too deep");
            return;
        }
        const uint64_t at = states[pack.id].header.leaf_dirs_offset + entry.offset;
        load(pack, at, entry.length, [self = alive(), this, pack, at, tileId, depth, then](const std::string& error) {
            if (self.expired()) {
                return;
            }
            if (!error.empty()) {
                then({}, error);
                return;
            }
            search(pack, states[pack.id].leaves[at], tileId, depth + 1, then);
        });
    }

    /// Makes a directory available: the root with the header when `at` is zero, a leaf otherwise. Concurrent callers
    /// share one read; a failed read is not remembered, so the next caller tries again.
    void load(const PackSet::Pack& pack, uint64_t at, uint32_t length, Done then) {
        auto& state = states[pack.id];
        if (at == 0 ? state.rootLoaded : state.leaves.count(at) > 0) {
            later([then] { then({}); });
            return;
        }
        auto& waiters = state.waiting[at];
        waiters.push_back(std::move(then));
        if (waiters.size() > 1) {
            return;
        }

        const auto span = at == 0 ? static_cast<uint32_t>(std::min(rootSpan, pack.size)) : length;
        read(pack,
             at,
             span,
             [self = alive(), this, id = pack.id, at](std::shared_ptr<const std::string> bytes,
                                                        const std::string& readError) {
                 if (self.expired()) {
                     return;
                 }
                 auto& state = states[id];
                 std::string error = readError;
                 if (bytes) {
                     try {
                         if (at == 0) {
                             state.header = pmtiles::deserialize_header(bytes->substr(0, 127));
                             state.root = parse(state.header,
                                                bytes->substr(state.header.root_dir_offset, state.header.root_dir_bytes));
                             state.rootLoaded = true;
                         } else {
                             state.leaves[at] = parse(state.header, *bytes);
                         }
                     } catch (const std::exception& e) {
                         error = std::string("The pack's directory is unreadable: ") + e.what();
                     }
                 }
                 auto waiters = std::move(state.waiting[at]);
                 state.waiting.erase(at);
                 for (auto& waiter : waiters) {
                     waiter(error);
                 }
             });
    }

    static Directory parse(const pmtiles::headerv3& header, const std::string& raw) {
        return pmtiles::deserialize_directory(
            header.internal_compression == pmtiles::COMPRESSION_GZIP ? mln::util::decompress(raw) : raw);
    }

    /// Lets a continuation tell whether the source is still there. Enough without a lock, because the continuations
    /// run on the source's own thread; not enable_shared_from_this, which never connects here, since the manager owns
    /// sources as shared_ptr<FileSource>.
    struct Life {};
    std::weak_ptr<Life> alive() const { return life; }

    const std::shared_ptr<Life> life = std::make_shared<Life>();
    const std::shared_ptr<PackSet> packs;
    mln::ResourceOptions resourceOptions;
    mln::ClientOptions clientOptions;
    std::map<int64_t, PackState> states;
};

/// Stands in for the ambient cache in a map whose tiles come from packs: it takes no request, so the loader goes
/// straight to the pack source. A missing cache cannot stand in, because the loader calls into it without checking.
class NoCache final : public mln::FileSource {
public:
    NoCache(const mln::ResourceOptions& resourceOptions_, const mln::ClientOptions& clientOptions_)
        : resourceOptions(resourceOptions_.clone()),
          clientOptions(clientOptions_.clone()) {}

    bool canRequest(const mln::Resource&) const override { return false; }
    std::unique_ptr<mln::AsyncRequest> request(const mln::Resource&, Callback) override { return nullptr; }
    void setResourceOptions(mln::ResourceOptions options) override { resourceOptions = std::move(options); }
    mln::ResourceOptions getResourceOptions() override { return resourceOptions.clone(); }
    void setClientOptions(mln::ClientOptions options) override { clientOptions = std::move(options); }
    mln::ClientOptions getClientOptions() override { return clientOptions.clone(); }

private:
    mln::ResourceOptions resourceOptions;
    mln::ClientOptions clientOptions;
};

PackSet* packsOf(const mln::ResourceOptions& options) {
    return static_cast<PackSet*>(options.platformContext());
}

} // namespace

void registerPackFileSources() {
    static std::once_flag once;
    std::call_once(once, [] {
        auto* manager = mln::FileSourceManager::get();
        manager->registerFileSourceFactory(
            mln::FileSourceType::Network,
            [](const mln::ResourceOptions& resourceOptions,
               const mln::ClientOptions& clientOptions) -> std::unique_ptr<mln::FileSource> {
                if (auto* packs = packsOf(resourceOptions)) {
                    return std::make_unique<PackFileSource>(packs->shared_from_this(), resourceOptions, clientOptions);
                }
                return std::make_unique<mln::OnlineFileSource>(resourceOptions, clientOptions);
            });
        manager->registerFileSourceFactory(
            mln::FileSourceType::Database,
            [](const mln::ResourceOptions& resourceOptions,
               const mln::ClientOptions& clientOptions) -> std::unique_ptr<mln::FileSource> {
                if (packsOf(resourceOptions)) {
                    return std::make_unique<NoCache>(resourceOptions, clientOptions);
                }
                return std::make_unique<mln::DatabaseFileSource>(resourceOptions, clientOptions);
            });
    });
}

} // namespace mapcontrol
