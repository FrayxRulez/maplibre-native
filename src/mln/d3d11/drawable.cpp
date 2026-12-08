#include <mln/d3d11/drawable.hpp>

#include <mln/d3d11/buffer_resource.hpp>
#include <mln/d3d11/context.hpp>
#include <mln/d3d11/drawable_impl.hpp>
#include <mln/d3d11/render_pass.hpp>
#include <mln/d3d11/texture2d.hpp>
#include <mln/d3d11/upload_pass.hpp>
#include <mln/d3d11/vertex_attribute.hpp>
#include <mln/gfx/color_mode.hpp>
#include <mln/gfx/depth_mode.hpp>
#include <mln/renderer/paint_parameters.hpp>
#include <mln/shaders/d3d11/shader_program.hpp>
#include <mln/util/hash.hpp>
#include <mln/util/logging.hpp>

#include <algorithm>
#include <cassert>

namespace mln {
namespace d3d11 {

struct IndexBuffer : public gfx::IndexBufferBase {
    IndexBuffer(std::unique_ptr<gfx::IndexBuffer>&& buffer_)
        : buffer(std::move(buffer_)) {}
    ~IndexBuffer() override = default;

    std::unique_ptr<gfx::IndexBuffer> buffer;
};

Drawable::Drawable(std::string name_)
    : gfx::Drawable(std::move(name_)),
      impl(std::make_unique<Impl>()) {}

Drawable::~Drawable() = default;

namespace {

D3D11_PRIMITIVE_TOPOLOGY getTopology(const gfx::DrawModeType type) noexcept {
    switch (type) {
        case gfx::DrawModeType::Points:
            return D3D11_PRIMITIVE_TOPOLOGY_POINTLIST;
        case gfx::DrawModeType::Lines:
            return D3D11_PRIMITIVE_TOPOLOGY_LINELIST;
        case gfx::DrawModeType::LineStrip:
            return D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP;
        case gfx::DrawModeType::Triangles:
            return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        default:
            assert(false);
            return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
    }
}

// Integer formats feed int/uint shader inputs unconverted, which is what the shaders' integer attributes expect.
DXGI_FORMAT getVertexFormat(gfx::AttributeDataType type) noexcept {
    switch (type) {
        case gfx::AttributeDataType::Byte:
            return DXGI_FORMAT_R8_SINT;
        case gfx::AttributeDataType::Byte2:
            return DXGI_FORMAT_R8G8_SINT;
        case gfx::AttributeDataType::Byte4:
            return DXGI_FORMAT_R8G8B8A8_SINT;
        case gfx::AttributeDataType::UByte:
            return DXGI_FORMAT_R8_UINT;
        case gfx::AttributeDataType::UByte2:
            return DXGI_FORMAT_R8G8_UINT;
        case gfx::AttributeDataType::UByte4:
            return DXGI_FORMAT_R8G8B8A8_UINT;
        case gfx::AttributeDataType::UByte4Normalized:
            return DXGI_FORMAT_R8G8B8A8_UNORM;
        case gfx::AttributeDataType::Short:
            return DXGI_FORMAT_R16_SINT;
        case gfx::AttributeDataType::Short2:
            return DXGI_FORMAT_R16G16_SINT;
        case gfx::AttributeDataType::Short4:
            return DXGI_FORMAT_R16G16B16A16_SINT;
        case gfx::AttributeDataType::UShort:
            return DXGI_FORMAT_R16_UINT;
        case gfx::AttributeDataType::UShort2:
            return DXGI_FORMAT_R16G16_UINT;
        case gfx::AttributeDataType::UShort4:
            return DXGI_FORMAT_R16G16B16A16_UINT;
        case gfx::AttributeDataType::Int:
            return DXGI_FORMAT_R32_SINT;
        case gfx::AttributeDataType::Int2:
            return DXGI_FORMAT_R32G32_SINT;
        case gfx::AttributeDataType::Int3:
            return DXGI_FORMAT_R32G32B32_SINT;
        case gfx::AttributeDataType::Int4:
            return DXGI_FORMAT_R32G32B32A32_SINT;
        case gfx::AttributeDataType::UInt:
            return DXGI_FORMAT_R32_UINT;
        case gfx::AttributeDataType::UInt2:
            return DXGI_FORMAT_R32G32_UINT;
        case gfx::AttributeDataType::UInt3:
            return DXGI_FORMAT_R32G32B32_UINT;
        case gfx::AttributeDataType::UInt4:
            return DXGI_FORMAT_R32G32B32A32_UINT;
        case gfx::AttributeDataType::Float:
            return DXGI_FORMAT_R32_FLOAT;
        case gfx::AttributeDataType::Float2:
            return DXGI_FORMAT_R32G32_FLOAT;
        case gfx::AttributeDataType::Float3:
            return DXGI_FORMAT_R32G32B32_FLOAT;
        case gfx::AttributeDataType::Float4:
            return DXGI_FORMAT_R32G32B32A32_FLOAT;
        default:
            assert(!"Unsupported vertex attribute format");
            return DXGI_FORMAT_UNKNOWN;
    }
}

ID3D11Buffer* getIndexBuffer(const gfx::IndexVectorBasePtr& indexes) noexcept {
    if (const auto* buf0 = indexes->getBuffer()) {
        if (const auto* buf1 = static_cast<const IndexBuffer*>(buf0)->buffer.get()) {
            return buf1->getResource<IndexBufferResource>().get().get();
        }
    }
    return nullptr;
}

} // namespace

void Drawable::setShader(gfx::ShaderProgramBasePtr value) {
    gfx::Drawable::setShader(std::move(value));
}

void Drawable::draw(PaintParameters& parameters) const {
    if (isCustom) {
        return;
    }
    if (!shader) {
        Log::Warning(Event::General, "Missing shader for drawable " + util::toString(getID()) + "/" + getName());
        assert(false);
        return;
    }

    auto& context = static_cast<Context&>(parameters.context);
    auto& renderPass = static_cast<RenderPass&>(*parameters.renderPass);
    const auto& d3dShader = static_cast<const ShaderProgram&>(*shader);

    auto* indexBuffer = impl->indexes ? getIndexBuffer(impl->indexes) : nullptr;
    if (!indexBuffer || impl->indexes->getDirty()) {
        assert(!"Index buffer not uploaded");
        return;
    }

    auto* inputLayout = d3dShader.getInputLayout(context.getDevice(),
                                                 impl->inputElementsHash,
                                                 impl->inputElements.data(),
                                                 static_cast<UINT>(impl->inputElements.size()));
    if (!inputLayout && !impl->inputElements.empty()) {
        return;
    }

    renderPass.setShaders(d3dShader.getVertexShader(), d3dShader.getPixelShader());
    renderPass.setInputLayout(inputLayout);
    bindAttributes(renderPass);
    bindTextures(renderPass);
    impl->uniformBuffers.bind(renderPass);
    renderPass.setIndexBuffer(indexBuffer);

    renderPass.setRasterizerState(context.getRasterizerState(getCullFaceMode()));

    const auto& scissor = parameters.scissorRect;
    renderPass.setScissorRect(scissor.x, scissor.y, scissor.width, scissor.height);

    renderPass.setBlendState(context.getBlendState(getColorMode()));

    // In 3D mode the layer group owns the stencil.
    if (!is3D) {
        const auto depthMode = getEnableDepth() ? parameters.depthModeForSublayer(getSubLayerIndex(), getDepthType())
                                                : gfx::DepthMode::disabled();
        const auto stencilMode = enableStencil ? parameters.stencilModeForClipping(tileID->toUnwrapped())
                                               : gfx::StencilMode::disabled();
        renderPass.setDepthStencilState(context.getDepthStencilState(depthMode, stencilMode),
                                        static_cast<UINT>(stencilMode.ref));
        renderPass.setDepthRange(depthMode.range);
    } else {
        renderPass.setDepthRange(parameters.depthModeFor3D().range);
    }

    auto* deviceContext = renderPass.getDeviceContext();
    for (const auto& seg_ : impl->segments) {
        const auto& segment = static_cast<DrawSegment&>(*seg_);
        const auto& mlSegment = segment.getSegment();
        if (mlSegment.indexLength == 0) {
            continue;
        }

        renderPass.setPrimitiveTopology(getTopology(segment.getMode().type));

        const auto indexCount = static_cast<UINT>(mlSegment.indexLength);
        const auto indexOffset = static_cast<UINT>(mlSegment.indexOffset);
        const auto baseVertex = static_cast<INT>(mlSegment.vertexOffset);
        if (mlSegment.instanceCount > 1 || mlSegment.baseInstance > 0) {
            deviceContext->DrawIndexedInstanced(indexCount,
                                                static_cast<UINT>(mlSegment.instanceCount),
                                                indexOffset,
                                                baseVertex,
                                                static_cast<UINT>(mlSegment.baseInstance));
        } else {
            deviceContext->DrawIndexed(indexCount, indexOffset, baseVertex);
        }

        context.renderingStats().numDrawCalls++;
        context.renderingStats().totalDrawCalls++;
    }
}

void Drawable::setIndexData(gfx::IndexVectorBasePtr indexes, std::vector<UniqueDrawSegment> segments) {
    assert(indexes && indexes->elements());
    impl->indexes = std::move(indexes);
    impl->segments = std::move(segments);
}

void Drawable::setVertices(std::vector<uint8_t>&& data, std::size_t count, gfx::AttributeDataType type) {
    impl->vertexCount = count;
    impl->vertexType = type;

    if (count && type != gfx::AttributeDataType::Invalid && !data.empty()) {
        if (!vertexAttributes) {
            vertexAttributes = std::make_shared<VertexAttributeArray>();
        }
        if (auto& attrib = vertexAttributes->set(impl->vertexAttrId, /*index=*/-1, type)) {
            attrib->setRawData(std::move(data));
            attrib->setStride(VertexAttribute::getStrideOf(type));
        } else {
            using namespace std::string_literals;
            Log::Warning(Event::General,
                         "Vertex attribute type mismatch: "s + name + " / " + util::toString(impl->vertexAttrId));
            assert(false);
        }
    }
}

void Drawable::updateVertexAttributes(gfx::VertexAttributeArrayPtr vertices,
                                      std::size_t vertexCount,
                                      gfx::DrawMode mode,
                                      gfx::IndexVectorBasePtr indexes,
                                      const SegmentBase* segments,
                                      std::size_t segmentCount) {
    gfx::Drawable::setVertexAttributes(std::move(vertices));
    impl->vertexCount = vertexCount;

    std::vector<UniqueDrawSegment> drawSegs;
    drawSegs.reserve(segmentCount);
    for (std::size_t i = 0; i < segmentCount; ++i) {
        const auto& seg = segments[i];
        auto segCopy = SegmentBase{
            seg.vertexOffset,
            seg.indexOffset,
            seg.vertexLength,
            seg.indexLength,
            seg.baseInstance,
            seg.instanceCount,
            seg.sortKey,
        };
        drawSegs.push_back(std::make_unique<Drawable::DrawSegment>(mode, std::move(segCopy)));
    }

    impl->indexes = std::move(indexes);
    impl->segments = std::move(drawSegs);
}

const gfx::UniformBufferArray& Drawable::getUniformBuffers() const {
    return impl->uniformBuffers;
}

gfx::UniformBufferArray& Drawable::mutableUniformBuffers() {
    return impl->uniformBuffers;
}

void Drawable::setVertexAttrId(const size_t id) {
    impl->vertexAttrId = id;
}

void Drawable::bindAttributes(RenderPass& renderPass) const {
    auto* zeroBuffer = renderPass.getContext().getZeroVertexBuffer().get();
    for (const auto& binding : impl->attributeBindings) {
        if (!binding) {
            continue;
        }
        const auto* resource = static_cast<const VertexBufferResource*>(binding->vertexBufferResource);
        if (resource && resource->get().get()) {
            renderPass.setVertexBuffer(binding->bufferIndex, resource->get().get(), binding->vertexStride);
        } else {
            renderPass.setVertexBuffer(binding->bufferIndex, zeroBuffer, 0);
        }
    }
}

void Drawable::bindTextures(RenderPass& renderPass) const {
    for (size_t id = 0; id < textures.size(); id++) {
        if (const auto& texture = textures[id]) {
            if (const auto& location = shader->getSamplerLocation(id)) {
                static_cast<Texture2D&>(*texture).bind(renderPass, static_cast<int32_t>(*location));
            }
        }
    }
}

void Drawable::upload(gfx::UploadPass& uploadPass_) {
    if (isCustom) {
        return;
    }
    if (!shader) {
        Log::Warning(Event::General, "Missing shader for drawable " + util::toString(getID()) + "/" + getName());
        assert(false);
        return;
    }

    auto& uploadPass = static_cast<UploadPass&>(uploadPass_);
    constexpr auto usage = gfx::BufferUsageType::StaticDraw;

    if (!impl->indexes || (impl->indexes->empty() && (!impl->indexes->getBuffer() || impl->indexes->getDirty()))) {
        assert(!"Missing index data");
        return;
    }

    if (!impl->indexes->getBuffer() || impl->indexes->getDirty()) {
        auto indexBufferResource = uploadPass.createIndexBufferResource(
            impl->indexes->data(), impl->indexes->bytes(), usage, /*persistent=*/false);
        auto indexBuffer = std::make_unique<gfx::IndexBuffer>(impl->indexes->elements(),
                                                              std::move(indexBufferResource));
        impl->indexes->setBuffer(std::make_unique<IndexBuffer>(std::move(indexBuffer)));
        impl->indexes->setDirty(false);
    }

    const bool buildVertexAttribs = impl->attributeBindings.empty() || !vertexAttributes || !attributeUpdateTime ||
                                    vertexAttributes->isModifiedAfter(*attributeUpdateTime);
    if (buildVertexAttribs) {
        if (!vertexAttributes) {
            vertexAttributes = std::make_shared<VertexAttributeArray>();
        }

        std::vector<std::unique_ptr<gfx::VertexBufferResource>> vertexBuffers;
        auto attributeBindings_ = uploadPass.buildAttributeBindings(impl->vertexCount,
                                                                    impl->vertexType,
                                                                    /*vertexAttributeIndex=*/-1,
                                                                    /*vertexData=*/{},
                                                                    shader->getVertexAttributes(),
                                                                    *vertexAttributes,
                                                                    usage,
                                                                    attributeUpdateTime,
                                                                    vertexBuffers);
        vertexAttributes->visitAttributes([](gfx::VertexAttribute& attrib) { attrib.setDirty(false); });
        impl->attributeBindings = std::move(attributeBindings_);

        // One input slot per attribute: the slot is the attribute index, and the HLSL semantic is A<index>.
        impl->inputElements.clear();
        std::size_t hash = 0;
        for (std::size_t index = 0; index < impl->attributeBindings.size(); index++) {
            const auto& binding = impl->attributeBindings[index];
            if (!binding) {
                continue;
            }
            const auto format = getVertexFormat(binding->attribute.dataType);
            const auto offset = binding->vertexBufferResource ? static_cast<UINT>(binding->attribute.offset) : 0;
            impl->inputElements.push_back({"A",
                                           static_cast<UINT>(index),
                                           format,
                                           binding->bufferIndex,
                                           offset,
                                           D3D11_INPUT_PER_VERTEX_DATA,
                                           0});
            util::hash_combine(hash, util::hash(index, format, binding->bufferIndex, offset));
        }
        impl->inputElementsHash = hash;
    }

    for (const auto& texture : textures) {
        if (texture && texture->needsUpload()) {
            texture->upload();
        }
    }

    attributeUpdateTime = util::MonotonicTimer::now();
}

} // namespace d3d11
} // namespace mln
