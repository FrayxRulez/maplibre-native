#include <mln/d3d11/vertex_attribute.hpp>

#include <mln/d3d11/upload_pass.hpp>
#include <mln/gfx/vertex_vector.hpp>

#include <cassert>

namespace mln {
namespace d3d11 {

const gfx::UniqueVertexBufferResource& VertexAttribute::getBuffer(gfx::VertexAttribute& attrib_,
                                                                  UploadPass& uploadPass,
                                                                  const gfx::BufferUsageType usage,
                                                                  bool forceUpdate) {
    if (!attrib_.getBuffer()) {
        auto& attrib = static_cast<VertexAttribute&>(attrib_);
        if (attrib.sharedRawData) {
            return uploadPass.getBuffer(attrib.sharedRawData, usage, forceUpdate);
        }
        if (!attrib.rawData.empty()) {
            auto buffer = uploadPass.createVertexBufferResource(
                attrib.rawData.data(), attrib.rawData.size(), usage, /*persistent=*/false);
            attrib.setBuffer(std::move(buffer));
            attrib.setRawData({});
            attrib_.setDirty(false);
        } else {
            assert(false);
        }
    }
    return attrib_.getBuffer();
}

} // namespace d3d11
} // namespace mln
