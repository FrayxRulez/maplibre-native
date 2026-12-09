#include <mln/software/vertex_attribute.hpp>

#include <mln/software/upload_pass.hpp>
#include <mln/gfx/vertex_vector.hpp>

#include <cassert>

namespace mln {
namespace software {

const gfx::UniqueVertexBufferResource& VertexAttribute::getBuffer(gfx::VertexAttribute& attrib,
                                                                  UploadPass& uploadPass,
                                                                  const gfx::BufferUsageType usage,
                                                                  bool forceUpdate) {
    if (!attrib.getBuffer()) {
        if (const auto& sharedRawData = attrib.getSharedRawData()) {
            return uploadPass.getBuffer(sharedRawData, usage, forceUpdate);
        }
        const auto& rawData = attrib.getRawData();
        if (!rawData.empty()) {
            attrib.setBuffer(uploadPass.createVertexBufferResource(
                rawData.data(), rawData.size(), usage, /*persistent=*/false));
            attrib.setRawData({});
            attrib.setDirty(false);
        } else {
            assert(false);
        }
    }
    return attrib.getBuffer();
}

} // namespace software
} // namespace mln
