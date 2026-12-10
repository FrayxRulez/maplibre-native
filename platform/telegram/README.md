# Telegram map releases

This module draws the offline map from a Telegram map release. Telegram builds the releases from
OpenStreetMap and serves them as ordinary documents. The module reads only the byte ranges a view
needs: the app never downloads the whole planet, and needs no tile server.

It depends on `mbgl-core` and on no platform code. Every Telegram app can link the same reader
and render with its own backend. The Direct3D 11 control under `platform/windows` is one host;
nothing here needs it.

The server side, and how a release is built and checked, is described in "Map packs over
MTProto": https://claude.ai/artifact/6kHFYArmZBHAD8kCPj24ct

## The API

From layer 238:

```
mapIndex#5d6f1e18 index:Document style:Document glyphs:Document = MapIndex;
messages.getMapIndex#b6a54610 version:int = MapIndex;
messages.getMapPacks#e05bab8a version:int roots:Vector<long> = Vector<Document>;
```

- `version` is the release to read. It comes from `map_version` in the app config. A release
  never changes; a new build is a new version.
- `getMapIndex` returns the release's three fixed files.
- `getMapPacks` returns the pack documents for the roots asked, in the order asked. A view needs
  several packs at once, so ask for them in one call. 53 roots in one call has been tested; the
  server's upper limit is not documented, so keep batches modest (32 works).
- Errors:
  - `MAP_VERSION_INVALID` for an unknown version;
  - `MAP_ROOT_INVALID` for a root not in the index;
  - `LIMIT_INVALID` for an empty list.
- The documents carry file references like any other. The origin needed to refresh one is the
  call that returned it: `getMapPacks(version, [root])` for a pack, `getMapIndex(version)` for the
  other three.

## The release

| File | Read how | What it is |
|---|---|---|
| `index.bin` | whole, once | `"MAPINDEX"`, u32 format (1), u32 count, then that many u64 roots in ascending order, all little-endian |
| `style.zip` | whole, once | `style.json` (light) and `style-dark.json` |
| `glyphs.zip` | by range | `glyphs/<fontstack>/<start>-<end>.pbf`, each entry deflated on its own; about 43 MB, no zip64 |
| a pack | by range | a PMTiles v3 archive of vector tiles, gzip-compressed, named by its root |

The relief is in packs too, of WebP tiles that hold heights in the terrarium encoding, down to zoom
8. Their roots are offset by `zoomStart(15)`, past every tile of the map, which sets them apart from
the map's in `index.bin` and in the names of the packs; inside a pack the ids are the plain ones.

A pack's root is a PMTiles tile id: `zoomStart(z) + d`, where `zoomStart(z) = (4^z - 1) / 3` and `d`
is the tile's Hilbert index at zoom `z`. A tile lives in the pack of the nearest of itself and its
ancestors that is a root. A parent's `d` is its child's `d >> 2`. `MapRelease::find` does this
walk.

The style's sources are `packs://{z}/{x}/{y}` and, for the relief, `packs://relief/{z}/{x}/{y}`, and its glyphs are `glyphs://{fontstack}/{range}.pbf`.
MapLibre percent-encodes the fontstack, and the reader decodes it. The style has no sprite.

## Using the reader

Build with `MLN_WITH_TELEGRAM=ON` and link `mbgl-telegram`. It is a static library that links
`mbgl-core`.

```cpp
#include <release_source.hpp>

// Once, before the first map is created.
mln::telegram::registerReleaseFileSources();

// One per release. The map holds a raw pointer to it, so it must outlive the map.
auto release = std::make_shared<mln::telegram::MapRelease>(
    indexBytes,        // index.bin, whole
    glyphsZipSize,     // the size of glyphs.zip, from its document
    [](mln::telegram::MapFile file, uint64_t pack, uint64_t offset, uint32_t length,
       mln::telegram::MapReadDone done) {
        // Read [offset, offset + length) of the pack whose root is `pack`, or of glyphs.zip,
        // then call done(bytes, {}) or done(nullptr, error).
    });

mln::ResourceOptions resources;
resources.withPlatformContext(release.get());
mln::Map map(frontend, observer, mapOptions, resources);
map.getStyle().loadJSON(styleJson);  // style.json or style-dark.json from style.zip
```

`registerReleaseFileSources` installs the release source as the factories `FileSourceManager`
uses for every map. A map whose `platformContext` is a `MapRelease` reads tiles and glyphs from
it and gets no ambient cache: the app's file store already holds what was downloaded, and a second
copy in MapLibre's database would only double the disk use. A map without a release keeps the
default sources.

### The reader's contract

- **Called on MapLibre's resource loader thread, which it must not block.** Start the download
  and return.
- **Answered exactly once, from any thread.** The answer is posted back to the loader's thread. A
  request MapLibre has cancelled in the meantime is dropped there.
- **Answered short only past the end of the file.** A pack's size is not in the index, so the
  first read of a pack asks for its first 16 KiB, which holds the PMTiles header and root
  directory. A small pack has fewer bytes than that. Otherwise, return exactly the range asked.
- **A failure is reported to MapLibre as a connection error, so it retries later.** Fail a read
  only when the download fails. A file that is still downloading is not a failure; answer once its
  bytes are in.
- `MapFile::Glyphs` reads pass `pack` as zero.

A view's first reads are:

1. the header and root directory of each pack it shows;
2. a leaf directory now and then;
3. the tiles themselves, a few KB to a few hundred KB each;
4. for glyphs, the tail of `glyphs.zip` once (the end of central directory and usually the
   directory itself), then one entry per glyph range drawn.

A view of a city in a script with many glyphs, such as Japanese, reads about 90 ranges of about
50 KB each. Serve repeated ranges from the downloaded file rather than the network.

## Attribution

The tiles are OpenStreetMap data under the ODbL, so the app must credit "© OpenStreetMap
contributors". The style's source carries that text as its `attribution`. The glyphs are drawn
from Noto fonts under the SIL Open Font License; the licence text is inside `glyphs.zip`.

## Trying a release without an app

`local_release.hpp` reads a release from a folder holding `index.bin`, `glyphs.zip` and
`packs/<root>.pmtiles`. Each read answers on a thread of its own, after an optional delay, as
downloads do. `mbgl-telegram-render` draws one view of such a folder to a PNG and logs every read
and its answer:

```
mbgl-telegram-render <release_dir> <style.json> <lon> <lat> <zoom> <out.png> [delay_ms]
```

Only the packs a view touches need to be in the folder. A read of a missing pack fails, and the
log names it.
