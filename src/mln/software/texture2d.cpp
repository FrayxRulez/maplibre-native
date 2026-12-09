#include <mln/software/texture2d.hpp>

#include <mln/gfx/context.hpp>

#include <cmath>
#include <cstring>

namespace mln {
namespace software {

namespace {

// Maps an integral texel coordinate to a valid index of `count` > 0 texels; NaN fails both tests and maps to 0.
uint32_t texelIndex(float i, uint32_t count, gfx::TextureWrapType wrap) noexcept {
    if (wrap == gfx::TextureWrapType::Repeat) {
        const auto n = static_cast<float>(count);
        i -= n * std::floor(i / n);
    }
    if (!(i > 0.0f)) {
        return 0;
    }
    if (!(i < static_cast<float>(count - 1))) {
        return count - 1;
    }
    return static_cast<uint32_t>(i);
}

float fraction(float value, float base) noexcept {
    const auto result = value - base;
    return (result >= 0.0f && result <= 1.0f) ? result : 0.0f;
}

} // namespace

Texture2D::Texture2D(gfx::Context& context_)
    : context(context_) {}

Texture2D::~Texture2D() {
    destroyStorage();
}

gfx::Texture2D& Texture2D::setSamplerConfiguration(const SamplerState& samplerState_) noexcept {
    samplerState = samplerState_;
    return *this;
}

gfx::Texture2D& Texture2D::setFormat(gfx::TexturePixelType pixelFormat_,
                                     gfx::TextureChannelDataType channelType_) noexcept {
    if (pixelFormat_ == pixelFormat && channelType_ == channelType) {
        return *this;
    }
    destroyStorage();
    pixelFormat = pixelFormat_;
    channelType = channelType_;
    return *this;
}

gfx::Texture2D& Texture2D::setSize(Size size_) noexcept {
    if (size_ == size) {
        return *this;
    }
    destroyStorage();
    size = size_;
    return *this;
}

gfx::Texture2D& Texture2D::setImage(std::shared_ptr<PremultipliedImage> image_) noexcept {
    image = std::move(image_);
    return *this;
}

size_t Texture2D::getDataSize() const noexcept {
    return checkedByteCount(size, getPixelStride()); // NOLINT(clang-analyzer-optin.cplusplus.VirtualCall)
}

size_t Texture2D::getPixelStride() const noexcept {
    switch (channelType) {
        case gfx::TextureChannelDataType::UnsignedByte:
            return 1 * numChannels(); // NOLINT(clang-analyzer-optin.cplusplus.VirtualCall)
        case gfx::TextureChannelDataType::HalfFloat:
            return 2 * numChannels(); // NOLINT(clang-analyzer-optin.cplusplus.VirtualCall)
        case gfx::TextureChannelDataType::Float:
            return 4 * numChannels(); // NOLINT(clang-analyzer-optin.cplusplus.VirtualCall)
    }
    return 0;
}

size_t Texture2D::numChannels() const noexcept {
    switch (pixelFormat) {
        case gfx::TexturePixelType::RGBA:
            return 4;
        case gfx::TexturePixelType::Alpha:
        case gfx::TexturePixelType::Stencil:
        case gfx::TexturePixelType::Depth:
        case gfx::TexturePixelType::Luminance:
            return 1;
    }
    return 0;
}

void Texture2D::create() {
    if (!storage.empty()) {
        return;
    }
    const auto bytes = getDataSize();
    if (bytes == 0) {
        return;
    }
    storage.assign(bytes, 0);

    // The shaders read single-channel textures through `.a`, as Direct3D 11's A8 format.
    const auto channels = numChannels();
    sampledTexelBytes = (channelType == gfx::TextureChannelDataType::UnsignedByte && (channels == 4 || channels == 1))
                            ? static_cast<uint32_t>(channels)
                            : 0;

    context.threadSafeAccessRenderingStats([&](gfx::RenderingStats& stats) {
        stats.numCreatedTextures++;
        stats.numActiveTextures++;
        stats.memTextures += static_cast<int>(bytes);
    });
}

void Texture2D::destroyStorage() noexcept {
    if (storage.empty()) {
        return;
    }
    const auto bytes = storage.size();
    std::vector<uint8_t>().swap(storage);
    sampledTexelBytes = 0;
    context.threadSafeAccessRenderingStats([&](gfx::RenderingStats& stats) {
        stats.numActiveTextures--;
        stats.memTextures -= static_cast<int>(bytes);
    });
}

void Texture2D::upload(const void* pixelData, const Size& size_) {
    setSize(size_);
    create();
    if (pixelData) {
        uploadSubRegion(pixelData, size, 0, 0);
    }
}

void Texture2D::uploadSubRegion(const void* pixelData, const Size& size_, uint16_t xOffset, uint16_t yOffset) noexcept {
    const auto pixelStride = getPixelStride();
    if (!pixelData || size_.isEmpty() || storage.empty() || storage.size() != checkedByteCount(size, pixelStride)) {
        return;
    }
    // Checked against the storage extent, so every row below is inside the storage.
    if (static_cast<uint64_t>(xOffset) + size_.width > size.width ||
        static_cast<uint64_t>(yOffset) + size_.height > size.height) {
        return;
    }

    const auto sourceRowBytes = static_cast<std::size_t>(size_.width) * pixelStride;
    const auto targetRowBytes = static_cast<std::size_t>(size.width) * pixelStride;
    const auto* source = static_cast<const uint8_t*>(pixelData);
    auto* target = storage.data() + static_cast<std::size_t>(xOffset) * pixelStride;
    for (uint32_t row = 0; row < size_.height; ++row) {
        std::memcpy(target + (static_cast<std::size_t>(yOffset) + row) * targetRowBytes,
                    source + static_cast<std::size_t>(row) * sourceRowBytes,
                    sourceRowBytes);
    }

    context.threadSafeAccessRenderingStats([&](gfx::RenderingStats& stats) {
        stats.numTextureUpdates++;
        stats.textureUpdateBytes += sourceRowBytes * size_.height;
    });
}

void Texture2D::upload() {
    if (image && image->valid()) {
        setFormat(gfx::TexturePixelType::RGBA, gfx::TextureChannelDataType::UnsignedByte);
        upload(image->data.get(), image->size);
        image.reset();
    }
}

std::array<float, 4> Texture2D::fetch(uint32_t x, uint32_t y) const noexcept {
    // `x` and `y` are valid indices, and the storage holds `size` texels of `sampledTexelBytes` bytes.
    constexpr float scale = 1.0f / 255.0f;
    const auto index = static_cast<std::size_t>(y) * size.width + x;
    if (sampledTexelBytes == 4) {
        const auto* texel = storage.data() + index * 4;
        return {texel[0] * scale, texel[1] * scale, texel[2] * scale, texel[3] * scale};
    }
    return {0.0f, 0.0f, 0.0f, storage[index] * scale};
}

std::array<float, 4> Texture2D::sample(float u, float v) const noexcept {
    if (sampledTexelBytes == 0) {
        return {};
    }
    const auto x = u * static_cast<float>(size.width);
    const auto y = v * static_cast<float>(size.height);
    if (samplerState.filter == gfx::TextureFilterType::Nearest) {
        return fetch(texelIndex(std::floor(x), size.width, samplerState.wrapU),
                     texelIndex(std::floor(y), size.height, samplerState.wrapV));
    }

    // Bilinear: the four texels around the sample point, whose centers are at half-integer coordinates.
    const auto left = std::floor(x - 0.5f);
    const auto top = std::floor(y - 0.5f);
    const auto fx = fraction(x - 0.5f, left);
    const auto fy = fraction(y - 0.5f, top);
    const auto x0 = texelIndex(left, size.width, samplerState.wrapU);
    const auto x1 = texelIndex(left + 1.0f, size.width, samplerState.wrapU);
    const auto y0 = texelIndex(top, size.height, samplerState.wrapV);
    const auto y1 = texelIndex(top + 1.0f, size.height, samplerState.wrapV);

    const auto t00 = fetch(x0, y0);
    const auto t10 = fetch(x1, y0);
    const auto t01 = fetch(x0, y1);
    const auto t11 = fetch(x1, y1);
    std::array<float, 4> result;
    for (std::size_t i = 0; i < 4; ++i) {
        const auto upper = t00[i] + (t10[i] - t00[i]) * fx;
        const auto lower = t01[i] + (t11[i] - t01[i]) * fx;
        result[i] = upper + (lower - upper) * fy;
    }
    return result;
}

} // namespace software
} // namespace mln
