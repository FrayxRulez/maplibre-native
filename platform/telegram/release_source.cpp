#include "release_source.hpp"

#include <mln/actor/scheduler.hpp>
#include <mln/storage/file_source.hpp>
#include <mln/storage/file_source_manager.hpp>
#include <mln/storage/resource.hpp>
#include <mln/storage/resource_options.hpp>
#include <mln/storage/response.hpp>
#include <mln/util/async_request.hpp>
#include <mln/util/client_options.hpp>
#include <mln/util/compression.hpp>
#include <mln/util/url.hpp>

#include <pmtiles.hpp>

#include <algorithm>
#include <cstring>
#include <functional>
#include <map>
#include <mutex>
#include <stdexcept>
#include <utility>
#include <vector>

namespace mln {
namespace telegram {

namespace {

constexpr const char* packScheme = "packs://";
constexpr const char* reliefScheme = "packs://relief/";
constexpr const char* glyphScheme = "glyphs://";

// The spec keeps the header and the root directory within the first 16 KiB.
constexpr uint64_t rootSpan = 16384;

constexpr char indexMagic[8] = {'M', 'A', 'P', 'I', 'N', 'D', 'E', 'X'};
constexpr uint32_t indexFormat = 1;

// The end of central directory record, and the most a zip comment can push it back from the end.
constexpr uint32_t endRecordSize = 22;
constexpr uint64_t zipTailSpan = endRecordSize + 0xFFFF;
constexpr uint32_t localHeaderSize = 30;
// A local header's extra field may differ from the central one; this much of it comes with the entry's first read.
constexpr uint32_t localExtraSlack = 256;

uint16_t le16(const std::string& bytes, size_t at) {
    return static_cast<uint16_t>(static_cast<uint8_t>(bytes[at]) | static_cast<uint8_t>(bytes[at + 1]) << 8);
}

uint32_t le32(const std::string& bytes, size_t at) {
    return le16(bytes, at) | static_cast<uint32_t>(le16(bytes, at + 2)) << 16;
}

uint64_t le64(const std::string& bytes, size_t at) {
    return le32(bytes, at) | static_cast<uint64_t>(le32(bytes, at + 4)) << 32;
}

uint64_t zoomStart(uint8_t z) {
    return ((uint64_t{1} << (2 * z)) - 1) / 3;
}

} // namespace

MapRelease::MapRelease(const std::string& index, uint64_t glyphsSize_, MapReader reader_)
    : glyphsSize(glyphsSize_),
      reader(std::move(reader_)) {
    if (index.size() < 16 || std::memcmp(index.data(), indexMagic, sizeof(indexMagic)) != 0) {
        throw std::runtime_error("The map index is not one");
    }
    if (le32(index, 8) != indexFormat) {
        throw std::runtime_error("The map index is in an unknown format");
    }
    const uint32_t count = le32(index, 12);
    if (count == 0 || index.size() != 16 + uint64_t{count} * 8) {
        throw std::runtime_error("The map index is cut short or lists no packs");
    }
    roots.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        roots.push_back(le64(index, 16 + size_t{i} * 8));
    }
    if (!std::is_sorted(roots.begin(), roots.end())) {
        throw std::runtime_error("The map index is out of order");
    }
}

std::optional<uint64_t> MapRelease::find(uint8_t z, uint32_t x, uint32_t y, bool relief) const {
    // Past every tile of the map, which ends at zoom 14.
    const uint64_t base = relief ? zoomStart(15) : 0;
    // Along the Hilbert curve a parent's place in its zoom is its child's >> 2, so the walk up needs no coordinates.
    uint64_t place = pmtiles::zxy_to_tileid(z, x, y) - zoomStart(z);
    for (;; --z, place >>= 2) {
        const uint64_t root = base + zoomStart(z) + place;
        if (std::binary_search(roots.begin(), roots.end(), root)) {
            return root;
        }
        if (z == 0) {
            return std::nullopt;
        }
    }
}

namespace {

using Entry = pmtiles::entryv3;
using Directory = std::vector<Entry>;

/// Serves packs:// tiles and glyphs:// ranges. Lives on the resource loader's thread, as does all its state: the reader
/// answers on any thread and every answer is brought back here before it is used.
class PackFileSource final : public mln::FileSource {
public:
    PackFileSource(std::shared_ptr<MapRelease> release_,
                   const mln::ResourceOptions& resourceOptions_,
                   const mln::ClientOptions& clientOptions_)
        : release(std::move(release_)),
          resourceOptions(resourceOptions_.clone()),
          clientOptions(clientOptions_.clone()) {}

    bool canRequest(const mln::Resource& resource) const override {
        return resource.url.rfind(packScheme, 0) == 0 || resource.url.rfind(glyphScheme, 0) == 0;
    }

    std::unique_ptr<mln::AsyncRequest> request(const mln::Resource& resource, Callback callback) override {
        auto request = std::make_unique<Request>();
        auto cancelled = request->cancelled;
        // Never answered from inside request(): the loader stores the returned request only after this returns.
        Respond respond = [cancelled, callback = std::move(callback)](const mln::Response& response) {
            if (!*cancelled) {
                callback(response);
            }
        };

        // A resource is first asked of the cache alone, then of the network. The release is not a cache, so the first
        // gets the miss a cache would answer; answered with the data, every tile would be read twice.
        if (!resource.hasLoadingMethod(mln::Resource::LoadingMethod::Network)) {
            later([respond] {
                mln::Response response;
                response.noContent = true;
                response.error = std::make_unique<mln::Response::Error>(mln::Response::Error::Reason::NotFound);
                respond(response);
            });
            return request;
        }

        if (resource.url.rfind(glyphScheme, 0) == 0) {
            requestGlyphs(resource.url.substr(std::strlen(glyphScheme)), std::move(respond));
        } else {
            requestTile(resource, std::move(respond));
        }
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

    using Respond = std::function<void(const mln::Response&)>;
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

    struct ZipEntry {
        uint64_t localOffset;
        uint32_t compressedSize;
        uint32_t size;
        uint32_t crc;
        uint16_t method;
        uint16_t nameLength;
    };

    /// Connection, so that MapLibre retries: a read fails when a download does, which may not last.
    static mln::Response failure(const std::string& error) {
        mln::Response response;
        response.error = std::make_unique<mln::Response::Error>(mln::Response::Error::Reason::Connection, error);
        return response;
    }

    static mln::Response empty() {
        mln::Response response;
        response.noContent = true;
        return response;
    }

    static void later(std::function<void()> task) { mln::Scheduler::GetCurrent()->schedule(std::move(task)); }

    void read(MapFile file, uint64_t pack, uint64_t offset, uint32_t length, Read then) {
        struct Result {
            std::shared_ptr<const std::string> bytes;
            std::string error;
        };
        auto result = std::make_shared<Result>();
        // Dropped, not run, if this thread's loop is gone by the time the reader answers.
        auto back = mln::Scheduler::GetCurrent()->bindOnce(
            [result, then = std::move(then)] { then(std::move(result->bytes), result->error); });
        release->reader(file,
                        pack,
                        offset,
                        length,
                        [result, back = std::move(back)](std::shared_ptr<const std::string> bytes,
                                                         const std::string& error) mutable {
                            result->error = bytes || !error.empty() ? error : "The map reader returned nothing";
                            result->bytes = std::move(bytes);
                            back();
                        });
    }

    // Tiles ------------------------------------------------------------------------------------------------------

    void requestTile(const mln::Resource& resource, Respond respond) {
        std::optional<uint64_t> pack;
        uint64_t tileId = 0;
        if (resource.tileData && resource.tileData->z >= 0 && resource.tileData->z <= 31) {
            const auto& tile = *resource.tileData;
            pack = release->find(static_cast<uint8_t>(tile.z),
                                 static_cast<uint32_t>(tile.x),
                                 static_cast<uint32_t>(tile.y),
                                 resource.url.rfind(reliefScheme, 0) == 0);
            tileId = pmtiles::zxy_to_tileid(
                static_cast<uint8_t>(tile.z), static_cast<uint32_t>(tile.x), static_cast<uint32_t>(tile.y));
        }
        if (!pack) {
            later([respond] { respond(empty()); });
            return;
        }

        locate(*pack, tileId, 0, [self = alive(), this, pack = *pack, respond](Entry entry, const std::string& error) {
            if (self.expired()) {
                return;
            }
            if (!error.empty()) {
                respond(failure(error));
                return;
            }
            if (entry.length == 0) {
                respond(empty());
                return;
            }
            const auto& header = states[pack].header;
            read(MapFile::Pack,
                 pack,
                 header.tile_data_offset + entry.offset,
                 entry.length,
                 [gzip = header.tile_compression == pmtiles::COMPRESSION_GZIP, length = entry.length, respond](
                     std::shared_ptr<const std::string> bytes, const std::string& error) {
                     if (!bytes) {
                         respond(failure(error));
                         return;
                     }
                     if (bytes->size() != length) {
                         respond(failure("The pack ends inside a tile"));
                         return;
                     }
                     mln::Response response;
                     try {
                         response.data = gzip ? std::make_shared<const std::string>(mln::util::decompress(*bytes))
                                              : std::move(bytes);
                     } catch (const std::exception& e) {
                         response.error = std::make_unique<mln::Response::Error>(mln::Response::Error::Reason::Other,
                                                                                 e.what());
                     }
                     respond(response);
                 });
        });
    }

    /// Finds the entry for a tile, reading the directories on its way that it has not read yet.
    void locate(uint64_t pack, uint64_t tileId, int depth, Located then) {
        load(pack, 0, 0, [self = alive(), this, pack, tileId, depth, then](const std::string& error) {
            if (self.expired()) {
                return;
            }
            if (!error.empty()) {
                then({}, error);
                return;
            }
            search(pack, states[pack].root, tileId, depth, then);
        });
    }

    void search(uint64_t pack, const Directory& directory, uint64_t tileId, int depth, Located then) {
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
        const uint64_t at = states[pack].header.leaf_dirs_offset + entry.offset;
        load(pack, at, entry.length, [self = alive(), this, pack, at, tileId, depth, then](const std::string& error) {
            if (self.expired()) {
                return;
            }
            if (!error.empty()) {
                then({}, error);
                return;
            }
            search(pack, states[pack].leaves[at], tileId, depth + 1, then);
        });
    }

    /// Makes a directory available: the root with the header when `at` is zero, a leaf otherwise. Concurrent callers
    /// share one read; a failed read is not remembered, so the next caller tries again.
    void load(uint64_t pack, uint64_t at, uint32_t length, Done then) {
        auto& state = states[pack];
        if (at == 0 ? state.rootLoaded : state.leaves.count(at) > 0) {
            later([then] { then({}); });
            return;
        }
        auto& waiters = state.waiting[at];
        waiters.push_back(std::move(then));
        if (waiters.size() > 1) {
            return;
        }

        read(MapFile::Pack,
             pack,
             at,
             at == 0 ? static_cast<uint32_t>(rootSpan) : length,
             [self = alive(), this, pack, at, length](std::shared_ptr<const std::string> bytes,
                                                      const std::string& readError) {
                 if (self.expired()) {
                     return;
                 }
                 auto& state = states[pack];
                 std::string error = readError;
                 if (bytes) {
                     try {
                         if (at == 0) {
                             if (bytes->size() < 127) {
                                 throw std::runtime_error("no header");
                             }
                             auto header = pmtiles::deserialize_header(bytes->substr(0, 127));
                             if (header.root_dir_offset + header.root_dir_bytes > bytes->size()) {
                                 throw std::runtime_error("the root directory is past the first 16 KiB");
                             }
                             state.root = parse(header,
                                                bytes->substr(header.root_dir_offset, header.root_dir_bytes));
                             state.header = header;
                             state.rootLoaded = true;
                         } else {
                             if (bytes->size() != length) {
                                 throw std::runtime_error("the pack ends inside a directory");
                             }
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

    // Glyphs -----------------------------------------------------------------------------------------------------

    /// `path` is what follows glyphs://: the percent-encoded font stack, a slash and the range, as start-end.pbf. Its
    /// entry in glyphs.zip is glyphs/<font stack>/<start>-<end>.pbf; a range the zip lacks has no glyphs.
    void requestGlyphs(const std::string& path, Respond respond) {
        const auto slash = path.rfind('/');
        if (slash == std::string::npos) {
            later([respond] { respond(empty()); });
            return;
        }
        const std::string name = "glyphs/" + mln::util::percentDecode(path.substr(0, slash)) + path.substr(slash);

        loadZip([self = alive(), this, name, respond](const std::string& error) {
            if (self.expired()) {
                return;
            }
            if (!error.empty()) {
                respond(failure(error));
                return;
            }
            const auto it = zipEntries.find(name);
            if (it == zipEntries.end()) {
                respond(empty());
                return;
            }
            readZipEntry(it->second, [respond](std::shared_ptr<const std::string> bytes, const std::string& error) {
                if (!bytes) {
                    respond(failure(error));
                    return;
                }
                mln::Response response;
                response.data = std::move(bytes);
                respond(response);
            });
        });
    }

    /// Reads glyphs.zip's central directory, once: its tail usually holds the whole directory, which is under 64 KiB
    /// for the ranges of two font stacks. Concurrent callers share the read; a failed one is tried again.
    void loadZip(Done then) {
        if (zipLoaded) {
            later([then] { then({}); });
            return;
        }
        zipWaiting.push_back(std::move(then));
        if (zipWaiting.size() > 1) {
            return;
        }
        if (release->glyphsSize < endRecordSize) {
            finishZip("The map has no glyphs");
            return;
        }

        const uint64_t tailStart = release->glyphsSize - std::min(release->glyphsSize, zipTailSpan);
        read(MapFile::Glyphs,
             0,
             tailStart,
             static_cast<uint32_t>(release->glyphsSize - tailStart),
             [self = alive(), this, tailStart](std::shared_ptr<const std::string> tail, const std::string& error) {
                 if (self.expired()) {
                     return;
                 }
                 if (!tail) {
                     finishZip(error);
                     return;
                 }
                 uint64_t directoryOffset = 0;
                 uint32_t directorySize = 0;
                 try {
                     const size_t end = endRecord(*tail);
                     directorySize = le32(*tail, end + 12);
                     directoryOffset = le32(*tail, end + 16);
                     if (directoryOffset >= tailStart && directoryOffset - tailStart + directorySize <= end) {
                         finishZip(parseDirectory(tail->substr(directoryOffset - tailStart, directorySize)));
                         return;
                     }
                 } catch (const std::exception& e) {
                     finishZip(std::string("glyphs.zip is unreadable: ") + e.what());
                     return;
                 }
                 read(MapFile::Glyphs,
                      0,
                      directoryOffset,
                      directorySize,
                      [self, this, directorySize](std::shared_ptr<const std::string> directory,
                                                  const std::string& error) {
                          if (self.expired()) {
                              return;
                          }
                          if (!directory) {
                              finishZip(error);
                          } else if (directory->size() != directorySize) {
                              finishZip("glyphs.zip ends inside its directory");
                          } else {
                              finishZip(parseDirectory(*directory));
                          }
                      });
             });
    }

    /// Where the end of central directory record starts in the tail of the zip.
    static size_t endRecord(const std::string& tail) {
        if (tail.size() < endRecordSize) {
            throw std::runtime_error("shorter than its end record");
        }
        for (size_t at = tail.size() - endRecordSize + 1; at-- > 0;) {
            if (le32(tail, at) == 0x06054b50 && at + endRecordSize + le16(tail, at + 20) == tail.size()) {
                return at;
            }
        }
        throw std::runtime_error("no end of central directory");
    }

    /// Fills zipEntries; returns why it could not, or nothing.
    std::string parseDirectory(const std::string& directory) {
        std::map<std::string, ZipEntry> entries;
        for (size_t at = 0; at < directory.size();) {
            if (at + 46 > directory.size() || le32(directory, at) != 0x02014b50) {
                return "glyphs.zip's directory is unreadable";
            }
            ZipEntry entry{};
            entry.method = le16(directory, at + 10);
            entry.crc = le32(directory, at + 16);
            entry.compressedSize = le32(directory, at + 20);
            entry.size = le32(directory, at + 24);
            entry.nameLength = le16(directory, at + 28);
            const uint16_t extraLength = le16(directory, at + 30);
            const uint16_t commentLength = le16(directory, at + 32);
            entry.localOffset = le32(directory, at + 42);
            if (at + 46 + entry.nameLength > directory.size()) {
                return "glyphs.zip's directory is cut short";
            }
            if (entry.compressedSize == 0xFFFFFFFF || entry.size == 0xFFFFFFFF || entry.localOffset == 0xFFFFFFFF) {
                return "glyphs.zip needs zip64, which is not read";
            }
            entries.emplace(directory.substr(at + 46, entry.nameLength), entry);
            at += 46 + size_t{entry.nameLength} + extraLength + commentLength;
        }
        zipEntries = std::move(entries);
        zipLoaded = true;
        return {};
    }

    void finishZip(const std::string& error) {
        auto waiters = std::move(zipWaiting);
        zipWaiting.clear();
        for (auto& waiter : waiters) {
            waiter(error);
        }
    }

    /// One read covers the local header and the data, unless the local extra field is longer than the slack.
    void readZipEntry(const ZipEntry& entry, Read then) {
        const uint32_t span = localHeaderSize + entry.nameLength + localExtraSlack + entry.compressedSize;
        read(MapFile::Glyphs,
             0,
             entry.localOffset,
             span,
             [self = alive(), this, entry, then](std::shared_ptr<const std::string> bytes, const std::string& error) {
                 if (self.expired()) {
                     return;
                 }
                 if (!bytes) {
                     then(nullptr, error);
                     return;
                 }
                 if (bytes->size() < localHeaderSize || le32(*bytes, 0) != 0x04034b50) {
                     then(nullptr, "glyphs.zip has no entry where its directory says");
                     return;
                 }
                 const uint64_t dataOffset = localHeaderSize + uint64_t{le16(*bytes, 26)} + le16(*bytes, 28);
                 if (dataOffset + entry.compressedSize <= bytes->size()) {
                     then(inflate(entry, bytes->substr(dataOffset, entry.compressedSize)), {});
                     return;
                 }
                 read(MapFile::Glyphs,
                      0,
                      entry.localOffset + dataOffset,
                      entry.compressedSize,
                      [entry, then](std::shared_ptr<const std::string> data, const std::string& error) {
                          if (!data || data->size() != entry.compressedSize) {
                              then(nullptr, data ? "glyphs.zip ends inside an entry" : error);
                              return;
                          }
                          then(inflate(entry, *data), {});
                      });
             });
    }

    /// The entry's bytes, or null when they do not unpack to what the directory says.
    static std::shared_ptr<const std::string> inflate(const ZipEntry& entry, const std::string& raw) {
        try {
            std::string data;
            if (entry.method == 0) {
                data = raw;
            } else if (entry.method == 8) {
                data = mln::util::decompress(raw, mln::util::CompressionFormat::DEFLATE);
            } else {
                return nullptr;
            }
            if (data.size() != entry.size || mln::util::crc32(data.data(), data.size()) != entry.crc) {
                return nullptr;
            }
            return std::make_shared<const std::string>(std::move(data));
        } catch (const std::exception&) {
            return nullptr;
        }
    }

    /// Lets a continuation tell whether the source is still there. Enough without a lock, because the continuations
    /// run on the source's own thread; not enable_shared_from_this, which never connects here, since the manager owns
    /// sources as shared_ptr<FileSource>.
    struct Life {};
    std::weak_ptr<Life> alive() const { return life; }

    const std::shared_ptr<Life> life = std::make_shared<Life>();
    const std::shared_ptr<MapRelease> release;
    mln::ResourceOptions resourceOptions;
    mln::ClientOptions clientOptions;
    std::map<uint64_t, PackState> states;
    bool zipLoaded = false;
    std::map<std::string, ZipEntry> zipEntries;
    std::vector<Done> zipWaiting;
};

/// Stands in for the ambient cache in a map whose tiles come from a release: it takes no request, so the loader goes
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

MapRelease* releaseOf(const mln::ResourceOptions& options) {
    return static_cast<MapRelease*>(options.platformContext());
}

} // namespace

void registerReleaseFileSources() {
    static std::once_flag once;
    std::call_once(once, [] {
        auto* manager = mln::FileSourceManager::get();
        auto network = manager->unRegisterFileSourceFactory(mln::FileSourceType::Network);
        auto database = manager->unRegisterFileSourceFactory(mln::FileSourceType::Database);
        manager->registerFileSourceFactory(
            mln::FileSourceType::Network,
            [network = std::move(network)](
                const mln::ResourceOptions& resourceOptions,
                const mln::ClientOptions& clientOptions) -> std::unique_ptr<mln::FileSource> {
                if (auto* release = releaseOf(resourceOptions)) {
                    return std::make_unique<PackFileSource>(
                        release->shared_from_this(), resourceOptions, clientOptions);
                }
                return network ? network(resourceOptions, clientOptions) : nullptr;
            });
        manager->registerFileSourceFactory(
            mln::FileSourceType::Database,
            [database = std::move(database)](
                const mln::ResourceOptions& resourceOptions,
                const mln::ClientOptions& clientOptions) -> std::unique_ptr<mln::FileSource> {
                if (releaseOf(resourceOptions)) {
                    return std::make_unique<NoCache>(resourceOptions, clientOptions);
                }
                return database ? database(resourceOptions, clientOptions) : nullptr;
            });
    });
}

} // namespace telegram
} // namespace mln
