#include <mln/software/drawable.hpp>

#include <mln/software/buffer_resource.hpp>
#include <mln/software/context.hpp>
#include <mln/software/drawable_impl.hpp>
#include <mln/software/rasterizer.hpp>
#include <mln/software/render_pass.hpp>
#include <mln/software/texture2d.hpp>
#include <mln/software/upload_pass.hpp>
#include <mln/software/vertex_attribute.hpp>
#include <mln/gfx/color_mode.hpp>
#include <mln/gfx/cull_face_mode.hpp>
#include <mln/gfx/depth_mode.hpp>
#include <mln/gfx/stencil_mode.hpp>
#include <mln/renderer/paint_parameters.hpp>
#include <mln/shaders/software/shader_program.hpp>
#include <mln/util/logging.hpp>

#include <algorithm>
#include <cassert>

namespace mln {
namespace software {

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

const IndexBufferResource* getIndexBuffer(const gfx::IndexVectorBasePtr& indexes) noexcept {
    if (const auto* buf0 = indexes->getBuffer()) {
        if (const auto* buf1 = static_cast<const IndexBuffer*>(buf0)->buffer.get()) {
            return &buf1->getResource<IndexBufferResource>();
        }
    }
    return nullptr;
}

} // namespace

void Drawable::setShader(gfx::ShaderProgramBasePtr value) {
    if (value != shader) {
        impl->attributeBindings.clear();
    }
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
    const auto& program = static_cast<const ShaderProgram&>(*shader).getProgram();

    const auto* indexBuffer = impl->indexes ? getIndexBuffer(impl->indexes) : nullptr;
    if (!indexBuffer || impl->indexes->getDirty()) {
        assert(!"Index buffer not uploaded");
        return;
    }

    impl->uniformBuffers.bindSoftware(renderPass);

    // The pass keeps every bound buffer alive through the draw, and the drawable keeps its vertex buffers.
    ShaderInputs inputs;
    for (std::size_t slot = 0; slot < inputs.uniforms.size(); slot++) {
        if (const auto* uniformBuffer = renderPass.getUniformBuffer(slot)) {
            inputs.uniforms[slot] = uniformBuffer->data();
            inputs.uniformSizes[slot] = uniformBuffer->getSize();
        }
    }
    const auto attributeCount = std::min(impl->attributeBindings.size(), inputs.attributes.size());
    for (std::size_t index = 0; index < attributeCount; index++) {
        const auto& binding = impl->attributeBindings[index];
        if (!binding) {
            continue;
        }
        const auto* resource = static_cast<const VertexBufferResource*>(binding->vertexBufferResource);
        inputs.attributes[index] = {
            .data = resource ? resource->get().data() : nullptr,
            .size = resource ? resource->getSizeInBytes() : 0,
            .stride = binding->vertexStride,
            .offset = binding->attribute.offset,
            .vertexOffset = binding->vertexOffset,
            .type = binding->attribute.dataType,
            .elementSize = gfx::VertexAttribute::getStrideOf(binding->attribute.dataType),
            .bound = true,
        };
    }
    for (std::size_t id = 0; id < textures.size(); id++) {
        if (const auto& texture = textures[id]) {
            const auto location = shader->getSamplerLocation(id);
            if (location && *location < inputs.textures.size()) {
                inputs.textures[*location] = static_cast<const Texture2D*>(texture.get());
            }
        }
    }

    // In 3D mode the stencil belongs to the layer group, which no layer of the software backend uses yet.
    auto depthMode = gfx::DepthMode::disabled();
    if (getEnableDepth()) {
        depthMode = is3D ? parameters.depthModeFor3D()
                         : parameters.depthModeForSublayer(static_cast<uint8_t>(getSubLayerIndex()), getDepthType());
    }
    const auto stencilMode = (enableStencil && !is3D && tileID)
                                 ? parameters.stencilModeForClipping(tileID->toUnwrapped())
                                 : gfx::StencilMode::disabled();
    const DrawState state{
        .color = getColorMode(),
        .depth = depthMode,
        .stencil = stencilMode,
        .cull = getCullFaceMode(),
        .scissor = parameters.scissorRect,
    };

    const auto& indexStorage = indexBuffer->get();
    const auto* indices = reinterpret_cast<const uint16_t*>(indexStorage.data());
    const auto indexCount = indexStorage.getSizeInBytes() / sizeof(uint16_t);
    auto& rasterizer = context.getRasterizer();
    for (const auto& seg_ : impl->segments) {
        const auto& segment = static_cast<const DrawSegment&>(*seg_);
        const auto& mlSegment = segment.getSegment();
        if (mlSegment.indexLength == 0) {
            continue;
        }

        rasterizer.draw(renderPass.getFramebuffer(),
                        state,
                        program,
                        inputs,
                        {
                            .mode = segment.getMode().type,
                            .indices = indices,
                            .indexCount = indexCount,
                            .indexOffset = mlSegment.indexOffset,
                            .indexLength = mlSegment.indexLength,
                            .baseVertex = mlSegment.vertexOffset,
                            .vertexCount = impl->vertexCount,
                        });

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
                                                                    static_cast<std::size_t>(-1),
                                                                    {},
                                                                    shader->getVertexAttributes(),
                                                                    *vertexAttributes,
                                                                    usage,
                                                                    attributeUpdateTime,
                                                                    vertexBuffers);
        vertexAttributes->visitAttributes([](gfx::VertexAttribute& attrib) { attrib.setDirty(false); });
        impl->attributeBindings = std::move(attributeBindings_);
    }

    for (const auto& texture : textures) {
        if (texture && texture->needsUpload()) {
            texture->upload();
        }
    }

    attributeUpdateTime = util::MonotonicTimer::now();
}

} // namespace software
} // namespace mln
