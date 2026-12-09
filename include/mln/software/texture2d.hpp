#pragma once

#include <mln/gfx/texture2d.hpp>
#include <mln/util/image.hpp>
#include <mln/util/size.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <span>
#include <vector>

namespace mln {

namespace gfx {
class Context;
} // namespace gfx

namespace software {

/// The largest width or height of a software texture or render target, as in Direct3D 11.
constexpr uint32_t maxDimension = 16384;

/// The byte length of an image with the given size and pixel stride, or zero when the size is empty, a side exceeds
/// `maxDimension` or the length does not fit in memory.
inline std::size_t checkedByteCount(Size size, std::size_t pixelStride) noexcept {
    if (size.isEmpty() || size.width > maxDimension || size.height > maxDimension || pixelStride == 0 ||
        pixelStride > 16) {
        return 0;
    }
    const auto bytes = static_cast<uint64_t>(size.width) * size.height * pixelStride;
    if (bytes > static_cast<uint64_t>(std::numeric_limits<std::ptrdiff_t>::max())) {
        return 0;
    }
    return static_cast<std::size_t>(bytes);
}

class Texture2D : public gfx::Texture2D {
public:
    Texture2D(gfx::Context&);
    ~Texture2D() override;

    gfx::Texture2D& setSamplerConfiguration(const SamplerState&) noexcept override;
    gfx::Texture2D& setFormat(gfx::TexturePixelType, gfx::TextureChannelDataType) noexcept override;
    gfx::Texture2D& setSize(Size size_) noexcept override;
    gfx::Texture2D& setImage(std::shared_ptr<PremultipliedImage>) noexcept override;

    gfx::TexturePixelType getFormat() const noexcept override { return pixelFormat; }
    Size getSize() const noexcept override { return size; }
    size_t getDataSize() const noexcept override;
    size_t getPixelStride() const noexcept override;
    size_t numChannels() const noexcept override;

    void create() override;
    void upload(const void* pixelData, const Size& size_) override;
    void uploadSubRegion(const void* pixelData, const Size& size, uint16_t xOffset, uint16_t yOffset) noexcept override;
    void upload() override;
    bool needsUpload() const noexcept override { return !!image; }

    /// Sample the texture with its sampler state at normalized coordinates, as a GPU would: 8-bit RGBA texels give
    /// (r, g, b, a) / 255 and 8-bit single channel texels give (0, 0, 0, a / 255). A texture without storage or with
    /// another format reads zero.
    std::array<float, 4> sample(float u, float v) const noexcept;

    /// The texel storage, rows top to bottom: `getDataSize()` bytes once `create()` allocated it, empty before. A
    /// render target draws into it and reads it back on the render thread.
    std::span<uint8_t> getStorage() noexcept { return storage; }
    std::span<const uint8_t> getStorage() const noexcept { return storage; }

private:
    void destroyStorage() noexcept;
    std::array<float, 4> fetch(uint32_t x, uint32_t y) const noexcept;

    gfx::Context& context;

    Size size{0, 0};
    gfx::TexturePixelType pixelFormat{gfx::TexturePixelType::RGBA};
    gfx::TextureChannelDataType channelType{gfx::TextureChannelDataType::UnsignedByte};
    SamplerState samplerState{};
    std::shared_ptr<PremultipliedImage> image;

    /// Rows top to bottom, `getPixelStride()` bytes per texel, allocated by `create()` for the current size and format.
    std::vector<uint8_t> storage;
    /// Bytes per texel that `sample` decodes: 4 or 1 for 8-bit storage, zero when the storage can't be sampled.
    uint32_t sampledTexelBytes = 0;
};

} // namespace software
} // namespace mln
