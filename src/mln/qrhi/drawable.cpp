#include <mln/qrhi/drawable.hpp>

#include <mln/qrhi/buffer_resource.hpp>
#include <mln/qrhi/context.hpp>
#include <mln/qrhi/drawable_impl.hpp>
#include <mln/qrhi/render_pass.hpp>
#include <mln/qrhi/renderer_backend.hpp>
#include <mln/qrhi/texture2d.hpp>
#include <mln/qrhi/upload_pass.hpp>
#include <mln/software/vertex_attribute.hpp>
#include <mln/gfx/color_mode.hpp>
#include <mln/gfx/cull_face_mode.hpp>
#include <mln/gfx/depth_mode.hpp>
#include <mln/gfx/stencil_mode.hpp>
#include <mln/renderer/paint_parameters.hpp>
#include <mln/shaders/qrhi/shader_program.hpp>
#include <mln/util/logging.hpp>

#include <algorithm>
#include <cassert>

namespace mln {
namespace qrhi {

namespace {

// QRhi's D3D11 backend binds at most eight vertex buffers in one call.
constexpr std::size_t maxVertexBindings = 8;

struct IndexBuffer : public gfx::IndexBufferBase {
    IndexBuffer(std::unique_ptr<gfx::IndexBuffer>&& buffer_)
        : buffer(std::move(buffer_)) {}
    ~IndexBuffer() override = default;

    std::unique_ptr<gfx::IndexBuffer> buffer;
};

const IndexBufferResource* getIndexBuffer(const gfx::IndexVectorBasePtr& indexes) noexcept {
    if (const auto* buf0 = indexes->getBuffer()) {
        if (const auto* buf1 = static_cast<const IndexBuffer*>(buf0)->buffer.get()) {
            return &buf1->getResource<IndexBufferResource>();
        }
    }
    return nullptr;
}

quint64 resourceId(const QRhiResource* resource) noexcept {
    return resource ? resource->globalResourceId() : 0;
}

ResourceIds resourceIds(const BindingResources& resources) noexcept {
    ResourceIds result{};
    auto next = result.begin();
    for (const auto* buffer : resources.buffers) {
        *next++ = resourceId(buffer);
    }
    for (std::size_t slot = 0; slot < resources.textures.size(); ++slot) {
        *next++ = resourceId(resources.textures[slot]);
        *next++ = resourceId(resources.samplers[slot]);
    }
    return result;
}

} // namespace

Drawable::Drawable(std::string name_)
    : gfx::Drawable(std::move(name_)),
      impl(std::make_unique<Impl>()) {}

Drawable::~Drawable() = default;

void Drawable::setShader(gfx::ShaderProgramBasePtr value) {
    if (value != shader) {
        impl->attributeBindings.clear();
        impl->streams.clear();
    }
    gfx::Drawable::setShader(std::move(value));
}

QRhiShaderResourceBindings* Drawable::getResourceBindings(Context& context,
                                                          const RenderPass& renderPass,
                                                          const ShaderProgram& program) const {
    const auto& stages = program.getStages().bindingStages;
    BindingResources resources;
    for (uint32_t binding = 0; binding < variantUBOBinding; ++binding) {
        if (!stages[binding]) {
            continue;
        }
        const auto* uniformBuffer = renderPass.getUniformBuffer(binding);
        if (!uniformBuffer) {
            context.getBackend().fail(program.getName() + " reads a uniform buffer no one bound");
            return nullptr;
        }
        resources.buffers[binding] = uniformBuffer->getBufferResource().get();
        if (!resources.buffers[binding]) {
            return nullptr;
        }
    }
    resources.buffers[variantUBOBinding] = program.getVariantBuffer();

    for (std::size_t id = 0; id < textures.size(); ++id) {
        const auto location = program.getSamplerLocation(id);
        if (!textures[id] || !location) {
            continue;
        }
        const auto slot = *location - firstSamplerBinding;
        const auto& texture = static_cast<const Texture2D&>(*textures[id]);
        resources.textures[slot] = texture.getRhiTexture();
        resources.samplers[slot] = context.getSampler(texture.getSamplerState());
    }
    for (std::size_t slot = 0; slot < resources.textures.size(); ++slot) {
        // A texture not uploaded yet draws nothing, as in the software backend.
        if (stages[firstSamplerBinding + slot] && (!resources.textures[slot] || !resources.samplers[slot])) {
            return nullptr;
        }
    }

    const auto ids = resourceIds(resources);
    if (impl->resourceBindings && ids == impl->resourceIds) {
        return impl->resourceBindings;
    }
    if (impl->resourceBindings) {
        context.releaseLater(std::exchange(impl->resourceBindings, nullptr));
    }
    impl->context = &context;
    impl->resourceBindings = context.createBindings(program.getStages(), resources);
    impl->resourceIds = ids;
    return impl->resourceBindings;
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
    const auto& program = static_cast<const ShaderProgram&>(*shader);

    const auto* indexBuffer = impl->indexes ? getIndexBuffer(impl->indexes) : nullptr;
    if (!indexBuffer || impl->indexes->getDirty()) {
        assert(!"Index buffer not uploaded");
        return;
    }

    impl->uniformBuffers.bindQRhi(renderPass);

    auto* commandBuffer = renderPass.getCommandBuffer();
    if (!commandBuffer || impl->streams.empty()) {
        return;
    }

    auto* indices = indexBuffer->get().get();
    auto* bindings = getResourceBindings(context, renderPass, program);
    if (!indices || !bindings) {
        return;
    }
    std::array<QRhiCommandBuffer::VertexInput, maxVertexBindings> inputs;
    const auto streamCount = impl->streams.size();
    for (std::size_t index = 0; index < streamCount; ++index) {
        const auto& stream = impl->streams[index];
        auto* buffer = stream.resource ? static_cast<const VertexBufferResource*>(stream.resource)->get().get()
                                       : context.getZeroVertexBuffer();
        if (!buffer) {
            return;
        }
        inputs[index] = {buffer, 0};
    }

    // In 3D mode the stencil belongs to the layer group, which no layer of this backend uses yet.
    auto depthMode = gfx::DepthMode::disabled();
    if (getEnableDepth()) {
        depthMode = is3D ? parameters.depthModeFor3D()
                         : parameters.depthModeForSublayer(static_cast<uint8_t>(getSubLayerIndex()), getDepthType());
    }
    const auto stencilMode = (enableStencil && !is3D && tileID)
                                 ? parameters.stencilModeForClipping(tileID->toUnwrapped())
                                 : gfx::StencilMode::disabled();
    const auto viewport = renderPass.getViewport(depthMode.range);
    const auto scissor = renderPass.getScissor(parameters.scissorRect);

    QRhiGraphicsPipeline* pipeline = nullptr;
    auto pipelineMode = gfx::DrawModeType::Triangles;
    for (const auto& seg_ : impl->segments) {
        const auto& segment = static_cast<const DrawSegment&>(*seg_);
        const auto& mlSegment = segment.getSegment();
        if (mlSegment.indexLength == 0) {
            continue;
        }

        const auto mode = segment.getMode().type;
        if (!pipeline || mode != pipelineMode) {
            pipeline = context.getPipeline(renderPass,
                                           program,
                                           impl->vertexLayout,
                                           mode,
                                           getColorMode(),
                                           depthMode,
                                           stencilMode,
                                           getCullFaceMode());
            if (!pipeline) {
                return;
            }
            pipelineMode = mode;
            commandBuffer->setGraphicsPipeline(pipeline);
            commandBuffer->setViewport(viewport);
            commandBuffer->setScissor(scissor);
            commandBuffer->setStencilRef(static_cast<quint32>(stencilMode.ref));
            commandBuffer->setShaderResources(bindings);
        }

        // The segment's base vertex is folded into the offsets, so the draw doesn't need QRhi's base vertex.
        for (std::size_t index = 0; index < streamCount; ++index) {
            const auto& stream = impl->streams[index];
            if (stream.resource) {
                inputs[index].second = static_cast<quint32>((stream.vertexOffset + mlSegment.vertexOffset) *
                                                            stream.stride);
            }
        }
        commandBuffer->setVertexInput(
            0, static_cast<int>(streamCount), inputs.data(), indices, 0, QRhiCommandBuffer::IndexUInt32);
        commandBuffer->drawIndexed(
            static_cast<quint32>(mlSegment.indexLength), 1, static_cast<quint32>(mlSegment.indexOffset));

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
            vertexAttributes = std::make_shared<software::VertexAttributeArray>();
        }
        if (auto& attrib = vertexAttributes->set(impl->vertexAttrId, /*index=*/-1, type)) {
            attrib->setRawData(std::move(data));
            attrib->setStride(gfx::VertexAttribute::getStrideOf(type));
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

void Drawable::buildVertexLayout(Context& context) {
    const auto& program = static_cast<const ShaderProgram&>(*shader);
    auto& streams = impl->streams;
    streams.clear();

    QVarLengthArray<QRhiVertexInputAttribute, shaders::maxAttributeCountPerShader> attributes;
    QVarLengthArray<VertexInput, shaders::maxAttributeCountPerShader> zeroInputs;
    for (const auto& input : program.getStages().inputs) {
        const auto index = static_cast<std::size_t>(input.location);
        const auto* binding = (index < impl->attributeBindings.size() && impl->attributeBindings[index])
                                  ? &*impl->attributeBindings[index]
                                  : nullptr;
        if (!binding || !binding->vertexBufferResource) {
            zeroInputs.push_back(input);
            continue;
        }
        const auto format = vertexInputFormat(binding->attribute.dataType);
        if (!format) {
            context.getBackend().fail(program.getName() + " has a vertex attribute of an unsupported type");
            streams.clear();
            return;
        }
        const auto streamIndex = std::find_if(streams.begin(),
                                              streams.end(),
                                              [&](const VertexStream& stream) {
                                                  return stream.resource == binding->vertexBufferResource &&
                                                         stream.stride == binding->vertexStride &&
                                                         stream.vertexOffset == binding->vertexOffset;
                                              }) -
                                 streams.begin();
        if (streamIndex == static_cast<std::ptrdiff_t>(streams.size())) {
            streams.push_back({binding->vertexBufferResource, binding->vertexStride, binding->vertexOffset});
        }
        attributes.push_back({static_cast<int>(streamIndex), input.location, *format, binding->attribute.offset});
    }
    if (!zeroInputs.empty()) {
        const auto streamIndex = static_cast<int>(streams.size());
        streams.push_back({nullptr, static_cast<uint32_t>(zeroVertexSize), 0});
        for (const auto& input : zeroInputs) {
            attributes.push_back({streamIndex, input.location, input.format, 0});
        }
    }
    if (streams.size() > maxVertexBindings) {
        context.getBackend().fail(program.getName() + " needs more than " + std::to_string(maxVertexBindings) +
                                  " vertex buffers");
        streams.clear();
        return;
    }

    QVarLengthArray<QRhiVertexInputBinding, maxVertexBindings> layoutBindings;
    for (const auto& stream : streams) {
        layoutBindings.push_back(stream.resource
                                     ? QRhiVertexInputBinding(stream.stride)
                                     : QRhiVertexInputBinding(stream.stride, QRhiVertexInputBinding::PerInstance, 1));
    }
    impl->vertexLayout.setBindings(layoutBindings.cbegin(), layoutBindings.cend());
    impl->vertexLayout.setAttributes(attributes.cbegin(), attributes.cend());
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
            vertexAttributes = std::make_shared<software::VertexAttributeArray>();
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
        buildVertexLayout(static_cast<Context&>(uploadPass.getContext()));
    }

    for (const auto& texture : textures) {
        if (texture && texture->needsUpload()) {
            texture->upload();
        }
    }

    attributeUpdateTime = util::MonotonicTimer::now();
}

} // namespace qrhi
} // namespace mln
