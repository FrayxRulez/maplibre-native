#include <mln/d3d11/context.hpp>

#include <mln/d3d11/command_encoder.hpp>
#include <mln/d3d11/drawable_builder.hpp>
#include <mln/d3d11/dynamic_texture.hpp>
#include <mln/d3d11/layer_group.hpp>
#include <mln/d3d11/offscreen_texture.hpp>
#include <mln/d3d11/render_pass.hpp>
#include <mln/d3d11/renderer_backend.hpp>
#include <mln/d3d11/texture2d.hpp>
#include <mln/d3d11/upload_pass.hpp>
#include <mln/d3d11/vertex_attribute.hpp>
#include <mln/gfx/cull_face_mode.hpp>
#include <mln/gfx/shader_registry.hpp>
#include <mln/renderer/render_static_data.hpp>
#include <mln/renderer/render_target.hpp>
#include <mln/renderer/globe_tile_mesh.hpp>
#include <mln/shaders/d3d11/clipping_mask.hpp>
#include <mln/shaders/d3d11/precompiled_shaders.hpp>
#include <mln/shaders/d3d11/shader_program.hpp>
#include <mln/shaders/program_parameters.hpp>
#include <mln/util/hash.hpp>
#include <mln/util/logging.hpp>
#include <mln/util/monotonic_timer.hpp>
#include <mln/util/subdivision_granularity.hpp>
#include <mln/util/thread_pool.hpp>

#include <d3dcompiler.h>

#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace mln {
namespace d3d11 {

namespace {

constexpr uint32_t maximumVertexBindingCount = D3D11_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT;

D3D11_BLEND blendFactor(gfx::ColorBlendFactorType factor, bool alpha) {
    switch (factor) {
        case gfx::ColorBlendFactorType::Zero:
            return D3D11_BLEND_ZERO;
        case gfx::ColorBlendFactorType::One:
            return D3D11_BLEND_ONE;
        case gfx::ColorBlendFactorType::SrcColor:
            return alpha ? D3D11_BLEND_SRC_ALPHA : D3D11_BLEND_SRC_COLOR;
        case gfx::ColorBlendFactorType::OneMinusSrcColor:
            return alpha ? D3D11_BLEND_INV_SRC_ALPHA : D3D11_BLEND_INV_SRC_COLOR;
        case gfx::ColorBlendFactorType::SrcAlpha:
            return D3D11_BLEND_SRC_ALPHA;
        case gfx::ColorBlendFactorType::OneMinusSrcAlpha:
            return D3D11_BLEND_INV_SRC_ALPHA;
        case gfx::ColorBlendFactorType::DstAlpha:
            return D3D11_BLEND_DEST_ALPHA;
        case gfx::ColorBlendFactorType::OneMinusDstAlpha:
            return D3D11_BLEND_INV_DEST_ALPHA;
        case gfx::ColorBlendFactorType::DstColor:
            return alpha ? D3D11_BLEND_DEST_ALPHA : D3D11_BLEND_DEST_COLOR;
        case gfx::ColorBlendFactorType::OneMinusDstColor:
            return alpha ? D3D11_BLEND_INV_DEST_ALPHA : D3D11_BLEND_INV_DEST_COLOR;
        case gfx::ColorBlendFactorType::SrcAlphaSaturate:
            return D3D11_BLEND_SRC_ALPHA_SAT;
        // D3D11 has a single blend factor, so the constant color and constant alpha factors share it.
        case gfx::ColorBlendFactorType::ConstantColor:
        case gfx::ColorBlendFactorType::ConstantAlpha:
            return D3D11_BLEND_BLEND_FACTOR;
        case gfx::ColorBlendFactorType::OneMinusConstantColor:
        case gfx::ColorBlendFactorType::OneMinusConstantAlpha:
            return D3D11_BLEND_INV_BLEND_FACTOR;
    }
    return D3D11_BLEND_ONE;
}

D3D11_BLEND_OP blendOperation(gfx::ColorBlendEquationType equation) {
    switch (equation) {
        case gfx::ColorBlendEquationType::Add:
            return D3D11_BLEND_OP_ADD;
        case gfx::ColorBlendEquationType::Subtract:
            return D3D11_BLEND_OP_SUBTRACT;
        case gfx::ColorBlendEquationType::ReverseSubtract:
            return D3D11_BLEND_OP_REV_SUBTRACT;
    }
    return D3D11_BLEND_OP_ADD;
}

D3D11_COMPARISON_FUNC comparison(gfx::DepthFunctionType func) {
    switch (func) {
        case gfx::DepthFunctionType::Never:
            return D3D11_COMPARISON_NEVER;
        case gfx::DepthFunctionType::Less:
            return D3D11_COMPARISON_LESS;
        case gfx::DepthFunctionType::Equal:
            return D3D11_COMPARISON_EQUAL;
        case gfx::DepthFunctionType::LessEqual:
            return D3D11_COMPARISON_LESS_EQUAL;
        case gfx::DepthFunctionType::Greater:
            return D3D11_COMPARISON_GREATER;
        case gfx::DepthFunctionType::NotEqual:
            return D3D11_COMPARISON_NOT_EQUAL;
        case gfx::DepthFunctionType::GreaterEqual:
            return D3D11_COMPARISON_GREATER_EQUAL;
        case gfx::DepthFunctionType::Always:
            return D3D11_COMPARISON_ALWAYS;
    }
    return D3D11_COMPARISON_ALWAYS;
}

D3D11_COMPARISON_FUNC comparison(gfx::StencilFunctionType func) {
    switch (func) {
        case gfx::StencilFunctionType::Never:
            return D3D11_COMPARISON_NEVER;
        case gfx::StencilFunctionType::Less:
            return D3D11_COMPARISON_LESS;
        case gfx::StencilFunctionType::Equal:
            return D3D11_COMPARISON_EQUAL;
        case gfx::StencilFunctionType::LessEqual:
            return D3D11_COMPARISON_LESS_EQUAL;
        case gfx::StencilFunctionType::Greater:
            return D3D11_COMPARISON_GREATER;
        case gfx::StencilFunctionType::NotEqual:
            return D3D11_COMPARISON_NOT_EQUAL;
        case gfx::StencilFunctionType::GreaterEqual:
            return D3D11_COMPARISON_GREATER_EQUAL;
        case gfx::StencilFunctionType::Always:
            return D3D11_COMPARISON_ALWAYS;
    }
    return D3D11_COMPARISON_ALWAYS;
}

D3D11_STENCIL_OP stencilOperation(gfx::StencilOpType op) {
    switch (op) {
        case gfx::StencilOpType::Zero:
            return D3D11_STENCIL_OP_ZERO;
        case gfx::StencilOpType::Keep:
            return D3D11_STENCIL_OP_KEEP;
        case gfx::StencilOpType::Replace:
            return D3D11_STENCIL_OP_REPLACE;
        case gfx::StencilOpType::Increment:
            return D3D11_STENCIL_OP_INCR_SAT;
        case gfx::StencilOpType::Decrement:
            return D3D11_STENCIL_OP_DECR_SAT;
        case gfx::StencilOpType::Invert:
            return D3D11_STENCIL_OP_INVERT;
        case gfx::StencilOpType::IncrementWrap:
            return D3D11_STENCIL_OP_INCR;
        case gfx::StencilOpType::DecrementWrap:
            return D3D11_STENCIL_OP_DECR;
    }
    return D3D11_STENCIL_OP_KEEP;
}

struct StencilTestVisitor {
    D3D11_COMPARISON_FUNC func;
    UINT8 readMask;

    template <gfx::StencilFunctionType F>
    void operator()(const gfx::StencilMode::SimpleTest<F>&) {
        func = comparison(F);
        readMask = 0xFF;
    }

    template <gfx::StencilFunctionType F>
    void operator()(const gfx::StencilMode::MaskedTest<F>& test) {
        func = comparison(F);
        readMask = static_cast<UINT8>(test.mask);
    }
};

class ShaderInclude;

} // namespace

Context::Context(RendererBackend& backend_)
    : gfx::Context(maximumVertexBindingCount),
      backend(backend_) {}

Context::~Context() noexcept {
    backend.getThreadPool().runRenderJobs(true /* closeQueue */);
    performCleanup();

    clipMaskShader.reset();
    for (size_t i = 0; i < globalUniformBuffers.allocatedSize(); i++) {
        globalUniformBuffers.set(i, nullptr);
    }
}

ID3D11Device* Context::getDevice() const {
    return backend.getDevice();
}

ID3D11DeviceContext* Context::getDeviceContext() const {
    return backend.getDeviceContext();
}

void Context::beginFrame() {
    backend.getThreadPool().runRenderJobs();
}

void Context::endFrame() {}

void Context::performCleanup() {
    stats.numDrawCalls = 0;
    stats.numFrames++;
}

std::unique_ptr<gfx::CommandEncoder> Context::createCommandEncoder() {
    return std::make_unique<CommandEncoder>(*this);
}

BufferResource Context::createBuffer(const void* data, std::size_t size, UINT bindFlags, bool dynamic) const {
    return {const_cast<Context&>(*this), data, size, bindFlags, dynamic};
}

namespace {

using Defines = std::vector<std::pair<std::string, std::string>>;

/// Identifies a compile by everything that feeds D3DCompile, so a shader edited after the table was built misses
/// instead of loading stale bytecode.
uint64_t shaderKey(std::string_view source, const char* target, const Defines& defines) {
    uint64_t hash = 0xcbf29ce484222325ull;
    const auto mix = [&](std::string_view text) {
        for (const char c : text) {
            hash = (hash ^ static_cast<uint8_t>(c)) * 0x100000001b3ull;
        }
        hash = (hash ^ 0xff) * 0x100000001b3ull;
    };
    mix(target);
    for (const auto& define : defines) {
        mix(define.first);
        mix(define.second);
    }
    mix(source);
    return hash;
}

/// Points at bytecode in the table. D3DCreateBlob would copy it, and would load d3dcompiler_47.dll, which is
/// delay-loaded so that only a shader missing from the table pays for it.
class TableBlob final : public ID3DBlob {
public:
    TableBlob(const void* data_, SIZE_T size_)
        : data(data_),
          size(size_) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override {
        if (riid == __uuidof(IUnknown) || riid == __uuidof(ID3D10Blob)) {
            AddRef();
            *object = this;
            return S_OK;
        }
        *object = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG remaining = --references;
        if (remaining == 0) {
            delete this;
        }
        return remaining;
    }

    // Writable by the interface's signature only; the D3D11 create calls read it.
    LPVOID STDMETHODCALLTYPE GetBufferPointer() override { return const_cast<void*>(data); }
    SIZE_T STDMETHODCALLTYPE GetBufferSize() override { return size; }

private:
    std::atomic<ULONG> references{1};
    const void* const data;
    const SIZE_T size;
};

ComPtr<ID3DBlob> findPrecompiled(uint64_t key) {
    const auto* const begin = shaders::d3d11::precompiledShaders;
    const auto* const end = begin + shaders::d3d11::precompiledShaderCount;
    const auto* const found = std::lower_bound(
        begin, end, key, [](const shaders::d3d11::PrecompiledShader& shader, uint64_t k) { return shader.key < k; });
    ComPtr<ID3DBlob> blob;
    if (found != end && found->key == key) {
        blob.Attach(new TableBlob(found->data, found->size));
    }
    return blob;
}

/// MLN_D3D11_SHADER_DUMP names a folder that receives every compile, for scripts/pack-d3d11-shaders.py. It bypasses
/// the table, so a regenerated table also drops the shaders no style uses any more.
const char* dumpFolder() {
    static const char* const folder = std::getenv("MLN_D3D11_SHADER_DUMP");
    return folder;
}

void dump(uint64_t key, const std::string& name, const Defines& defines, ID3DBlob* bytecode) {
    const char* const folder = dumpFolder();
    if (!folder) {
        return;
    }
    char file[17];
    std::snprintf(file, sizeof(file), "%016llx", static_cast<unsigned long long>(key));
    const std::string path = std::string(folder) + "/" + file;
    if (FILE* out = std::fopen((path + ".dxbc").c_str(), "wb")) {
        std::fwrite(bytecode->GetBufferPointer(), 1, bytecode->GetBufferSize(), out);
        std::fclose(out);
    }
    if (FILE* out = std::fopen((path + ".txt").c_str(), "w")) {
        std::fprintf(out, "%s\n", name.c_str());
        for (const auto& define : defines) {
            std::fprintf(out, "%s=%s\n", define.first.c_str(), define.second.c_str());
        }
        std::fclose(out);
    }
}

ComPtr<ID3DBlob> compile(const std::string& name,
                         std::string_view source,
                         const char* entryPoint,
                         const char* target,
                         const Defines& defines,
                         bool& compiled) {
    const auto key = shaderKey(source, target, defines);
    if (!dumpFolder()) {
        if (auto bytecode = findPrecompiled(key)) {
            return bytecode;
        }
    }

    // D3D_SHADER_MACRO points at the strings, so they have to outlive the compile.
    std::vector<D3D_SHADER_MACRO> macros;
    macros.reserve(defines.size() + 1);
    for (const auto& define : defines) {
        macros.push_back({define.first.c_str(), define.second.c_str()});
    }
    macros.push_back({nullptr, nullptr});

    ComPtr<ID3DBlob> bytecode;
    ComPtr<ID3DBlob> errors;
    const HRESULT hr = D3DCompile(source.data(),
                                  source.size(),
                                  name.c_str(),
                                  macros.data(),
                                  nullptr,
                                  entryPoint,
                                  target,
                                  D3DCOMPILE_OPTIMIZATION_LEVEL3,
                                  0,
                                  &bytecode,
                                  &errors);
    if (FAILED(hr)) {
        const std::string message = errors ? std::string(static_cast<const char*>(errors->GetBufferPointer()),
                                                         errors->GetBufferSize())
                                           : std::to_string(hr);
        Log::Error(Event::Shader, name + " " + entryPoint + " compile failed: " + message);
        return {};
    }
    compiled = true;
    dump(key, name, defines, bytecode.Get());
    return bytecode;
}

} // namespace

UniqueShaderProgram Context::createProgram(shaders::BuiltIn shaderID,
                                           std::string name,
                                           const std::string_view source,
                                           const ProgramParameters& programParameters,
                                           const mln::unordered_map<std::string, std::string>& additionalDefines) {
    Defines defines;
    for (const auto& define : programParameters.getDefines()) {
        // The shaders read the pixel ratio from the paint constants, so one bytecode serves every display scale.
        if (define.first != "DEVICE_PIXEL_RATIO") {
            defines.emplace_back(define.first, define.second.empty() ? "1" : define.second);
        }
    }
    for (const auto& define : additionalDefines) {
        defines.emplace_back(define.first, define.second.empty() ? "1" : define.second);
    }
    // Both maps are unordered, and the key must not depend on their iteration order.
    std::sort(defines.begin(), defines.end());

    std::string defineStr;
    for (const auto& define : defines) {
        defineStr += "#define " + define.first + " " + define.second + "\n";
    }

    observer->onPreCompileShader(shaderID, gfx::Backend::Type::D3D11, defineStr);

    // Shader model 4 runs on every feature level the backend accepts.
    const auto start = util::MonotonicTimer::now();
    bool compiled = false;
    auto vertexBytecode = compile(name, source, "vertexMain", "vs_4_0", defines, compiled);
    auto pixelBytecode = vertexBytecode ? compile(name, source, "fragmentMain", "ps_4_0", defines, compiled) : nullptr;

    if (!vertexBytecode || !pixelBytecode) {
        observer->onShaderCompileFailed(shaderID, gfx::Backend::Type::D3D11, defineStr);
        return nullptr;
    }

    ComPtr<ID3D11VertexShader> vertexShader;
    ComPtr<ID3D11PixelShader> pixelShader;
    if (FAILED(getDevice()->CreateVertexShader(
            vertexBytecode->GetBufferPointer(), vertexBytecode->GetBufferSize(), nullptr, &vertexShader)) ||
        FAILED(getDevice()->CreatePixelShader(
            pixelBytecode->GetBufferPointer(), pixelBytecode->GetBufferSize(), nullptr, &pixelShader))) {
        Log::Error(Event::Shader, name + " shader creation failed");
        observer->onShaderCompileFailed(shaderID, gfx::Backend::Type::D3D11, defineStr);
        return nullptr;
    }

    const auto elapsed = util::MonotonicTimer::now() - start;
    Log::Info(Event::Shader,
              name + (compiled ? " compiled in " : " loaded precompiled in ") +
                  std::to_string(std::chrono::duration<double, std::milli>(elapsed).count()) + " ms");

    auto shader = std::make_unique<ShaderProgram>(
        std::move(name), std::move(vertexShader), std::move(pixelShader), std::move(vertexBytecode));
    observer->onPostCompileShader(shaderID, gfx::Backend::Type::D3D11, defineStr);
    return shader;
}

gfx::UniqueDrawableBuilder Context::createDrawableBuilder(std::string name) {
    return std::make_unique<DrawableBuilder>(std::move(name));
}

gfx::UniformBufferPtr Context::createUniformBuffer(const void* data, std::size_t size, bool, bool) {
    return std::make_shared<UniformBuffer>(createBuffer(data, size, D3D11_BIND_CONSTANT_BUFFER, /*dynamic=*/true));
}

gfx::UniqueUniformBufferArray Context::createLayerUniformBufferArray() {
    return std::make_unique<UniformBufferArray>();
}

gfx::ShaderProgramBasePtr Context::getGenericShader(gfx::ShaderRegistry& shaders,
                                                    const std::string& name,
                                                    gfx::ProjectionVariant variant) {
    const auto shaderGroup = shaders.getShaderGroup(name);
    auto shader = shaderGroup ? shaderGroup->getOrCreateShader(*this, {}, variant) : gfx::ShaderProgramBasePtr{};
    return std::static_pointer_cast<gfx::ShaderProgramBase>(std::move(shader));
}

TileLayerGroupPtr Context::createTileLayerGroup(int32_t layerIndex, std::size_t initialCapacity, std::string name) {
    auto group = std::make_shared<TileLayerGroup>(layerIndex, initialCapacity, std::move(name));
    group->setObserver(observer);
    return group;
}

LayerGroupPtr Context::createLayerGroup(int32_t layerIndex, std::size_t initialCapacity, std::string name) {
    auto group = std::make_shared<LayerGroup>(layerIndex, initialCapacity, std::move(name));
    group->setObserver(observer);
    return group;
}

gfx::Texture2DPtr Context::createTexture2D() {
    return std::make_shared<Texture2D>(*this);
}

gfx::DynamicTexturePtr Context::createDynamicTexture(Size size, gfx::TexturePixelType pixelType) {
    return std::make_shared<DynamicTexture>(*this, size, pixelType);
}

RenderTargetPtr Context::createRenderTarget(const Size size, const gfx::TextureChannelDataType type) {
    return std::make_shared<RenderTarget>(*this, size, type);
}

void Context::resetState(gfx::DepthMode, gfx::ColorMode) {}

void Context::setDirtyState() {}

std::unique_ptr<gfx::OffscreenTexture> Context::createOffscreenTexture(Size size,
                                                                       gfx::TextureChannelDataType type,
                                                                       bool depth,
                                                                       bool stencil) {
    return std::make_unique<OffscreenTexture>(*this, size, type, depth, stencil);
}

std::unique_ptr<gfx::OffscreenTexture> Context::createOffscreenTexture(Size size, gfx::TextureChannelDataType type) {
    return createOffscreenTexture(size, type, false, false);
}

std::unique_ptr<gfx::RenderbufferResource> Context::createRenderbufferResource(gfx::RenderbufferPixelType, Size) {
    return std::make_unique<RenderbufferResource>();
}

std::unique_ptr<gfx::DrawScopeResource> Context::createDrawScopeResource() {
    assert(false);
    return nullptr;
}

gfx::VertexAttributeArrayPtr Context::createVertexAttributeArray() const {
    return std::make_shared<VertexAttributeArray>();
}

void Context::clearStencilBuffer(int32_t) {
    // See `PaintParameters::clearStencil`
    assert(false);
}

bool Context::emplaceOrUpdateUniformBuffer(gfx::UniformBufferPtr& buffer,
                                           const void* data,
                                           std::size_t size,
                                           bool persistent) {
    if (buffer) {
        buffer->update(data, size);
        return false;
    }
    buffer = createUniformBuffer(data, size, persistent);
    return true;
}

void Context::bindGlobalUniformBuffers(gfx::RenderPass& renderPass) const noexcept {
    globalUniformBuffers.bindD3D11(static_cast<RenderPass&>(renderPass));
}

ID3D11BlendState* Context::getBlendState(const gfx::ColorMode& colorMode) {
    const auto blendEnabled = !colorMode.blendFunction.is<gfx::ColorMode::Replace>();
    auto equation = gfx::ColorBlendEquationType::Add;
    auto srcFactor = gfx::ColorBlendFactorType::One;
    auto dstFactor = gfx::ColorBlendFactorType::Zero;
    if (blendEnabled) {
        apply_visitor(
            [&](const auto& blendFunction) {
                equation = gfx::ColorBlendEquationType(blendFunction.equation);
                srcFactor = blendFunction.srcFactor;
                dstFactor = blendFunction.dstFactor;
            },
            colorMode.blendFunction);
    }

    const auto hash = util::hash(blendEnabled,
                                 equation,
                                 srcFactor,
                                 dstFactor,
                                 colorMode.mask.r,
                                 colorMode.mask.g,
                                 colorMode.mask.b,
                                 colorMode.mask.a);
    auto& state = blendStates[hash];
    if (!state) {
        D3D11_BLEND_DESC desc{};
        auto& target = desc.RenderTarget[0];
        target.BlendEnable = blendEnabled;
        target.SrcBlend = blendFactor(srcFactor, false);
        target.DestBlend = blendFactor(dstFactor, false);
        target.BlendOp = blendOperation(equation);
        target.SrcBlendAlpha = blendFactor(srcFactor, true);
        target.DestBlendAlpha = blendFactor(dstFactor, true);
        target.BlendOpAlpha = blendOperation(equation);
        target.RenderTargetWriteMask = static_cast<UINT8>(
            (colorMode.mask.r ? D3D11_COLOR_WRITE_ENABLE_RED : 0) |
            (colorMode.mask.g ? D3D11_COLOR_WRITE_ENABLE_GREEN : 0) |
            (colorMode.mask.b ? D3D11_COLOR_WRITE_ENABLE_BLUE : 0) |
            (colorMode.mask.a ? D3D11_COLOR_WRITE_ENABLE_ALPHA : 0));
        getDevice()->CreateBlendState(&desc, &state);
    }
    return state.Get();
}

ID3D11DepthStencilState* Context::getDepthStencilState(const gfx::DepthMode& depthMode,
                                                       const gfx::StencilMode& stencilMode) {
    StencilTestVisitor test{D3D11_COMPARISON_ALWAYS, 0xFF};
    apply_visitor(test, stencilMode.test);

    // The reference value is not part of the state: it is given when the state is bound.
    const auto hash = util::hash(depthMode.func,
                                 depthMode.mask,
                                 test.func,
                                 test.readMask,
                                 stencilMode.mask,
                                 stencilMode.fail,
                                 stencilMode.depthFail,
                                 stencilMode.pass);
    auto& state = depthStencilStates[hash];
    if (!state) {
        D3D11_DEPTH_STENCIL_DESC desc{};
        desc.DepthEnable = TRUE;
        desc.DepthWriteMask = depthMode.mask == gfx::DepthMaskType::ReadWrite ? D3D11_DEPTH_WRITE_MASK_ALL
                                                                               : D3D11_DEPTH_WRITE_MASK_ZERO;
        desc.DepthFunc = comparison(depthMode.func);
        desc.StencilEnable = TRUE;
        desc.StencilReadMask = test.readMask;
        desc.StencilWriteMask = static_cast<UINT8>(stencilMode.mask);
        desc.FrontFace.StencilFunc = test.func;
        desc.FrontFace.StencilFailOp = stencilOperation(stencilMode.fail);
        desc.FrontFace.StencilDepthFailOp = stencilOperation(stencilMode.depthFail);
        desc.FrontFace.StencilPassOp = stencilOperation(stencilMode.pass);
        desc.BackFace = desc.FrontFace;
        getDevice()->CreateDepthStencilState(&desc, &state);
    }
    return state.Get();
}

ID3D11RasterizerState* Context::getRasterizerState(const gfx::CullFaceMode& cullFaceMode) {
    D3D11_CULL_MODE cull = D3D11_CULL_NONE;
    if (cullFaceMode.enabled) {
        switch (cullFaceMode.side) {
            case gfx::CullFaceSideType::Front:
                cull = D3D11_CULL_FRONT;
                break;
            case gfx::CullFaceSideType::Back:
                cull = D3D11_CULL_BACK;
                break;
            default:
                break;
        }
    }
    const bool counterClockwise = cullFaceMode.winding == gfx::CullFaceWindingType::CounterClockwise;

    const auto hash = util::hash(cull, counterClockwise);
    auto& state = rasterizerStates[hash];
    if (!state) {
        D3D11_RASTERIZER_DESC desc{};
        desc.FillMode = D3D11_FILL_SOLID;
        desc.CullMode = cull;
        desc.FrontCounterClockwise = counterClockwise;
        desc.DepthClipEnable = TRUE;
        desc.ScissorEnable = TRUE;
        getDevice()->CreateRasterizerState(&desc, &state);
    }
    return state.Get();
}

ID3D11SamplerState* Context::getSamplerState(gfx::TextureFilterType filter,
                                             gfx::TextureWrapType wrapU,
                                             gfx::TextureWrapType wrapV) {
    const auto hash = util::hash(filter, wrapU, wrapV);
    auto& state = samplerStates[hash];
    if (!state) {
        const auto address = [](gfx::TextureWrapType wrap) {
            return wrap == gfx::TextureWrapType::Clamp ? D3D11_TEXTURE_ADDRESS_CLAMP : D3D11_TEXTURE_ADDRESS_WRAP;
        };
        D3D11_SAMPLER_DESC desc{};
        desc.Filter = filter == gfx::TextureFilterType::Nearest ? D3D11_FILTER_MIN_MAG_MIP_POINT
                                                                : D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        desc.AddressU = address(wrapU);
        desc.AddressV = address(wrapV);
        desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        desc.ComparisonFunc = D3D11_COMPARISON_NEVER;
        desc.MaxLOD = D3D11_FLOAT32_MAX;
        getDevice()->CreateSamplerState(&desc, &state);
    }
    return state.Get();
}

const BufferResource& Context::getTileVertexBuffer() {
    if (!tileVertexBuffer) {
        const auto vertices = RenderStaticData::tileVertices();
        tileVertexBuffer.emplace(createBuffer(vertices.data(), vertices.bytes(), D3D11_BIND_VERTEX_BUFFER, false));
    }
    return *tileVertexBuffer;
}

const BufferResource& Context::getTileIndexBuffer() {
    if (!tileIndexBuffer) {
        const auto indexes = RenderStaticData::quadTriangleIndices();
        tileIndexBuffer.emplace(createBuffer(indexes.data(), indexes.bytes(), D3D11_BIND_INDEX_BUFFER, false));
    }
    return *tileIndexBuffer;
}

const BufferResource& Context::getZeroVertexBuffer() {
    if (!zeroVertexBuffer) {
        zeroVertexBuffer.emplace(createBuffer(nullptr, 64, D3D11_BIND_VERTEX_BUFFER, false));
    }
    return *zeroVertexBuffer;
}

namespace {
const auto clipMaskStencilMode = gfx::StencilMode{
    .test = gfx::StencilMode::Always(),
    .ref = 0,
    .mask = 0b11111111,
    .fail = gfx::StencilOpType::Keep,
    .depthFail = gfx::StencilOpType::Keep,
    .pass = gfx::StencilOpType::Replace,
};
const auto clipMaskDepthMode = gfx::DepthMode{
    .func = gfx::DepthFunctionType::Always, .mask = gfx::DepthMaskType::ReadOnly, .range = {0.0f, 1.0f}};
} // namespace

bool Context::renderTileClippingMasks(gfx::RenderPass& renderPass,
                                      RenderStaticData& staticData,
                                      const std::vector<shaders::ClipUBO>& tileUBOs) {
    if (!clipMaskShader) {
        if (const auto group = staticData.shaders->getShaderGroup("ClippingMaskProgram")) {
            clipMaskShader = std::static_pointer_cast<gfx::ShaderProgramBase>(
                group->getOrCreateShader(*this, {}, gfx::ProjectionVariant::Mercator));
        }
    }
    if (!clipMaskShader) {
        assert(!"Failed to create shader for clip masking");
        return false;
    }

    const auto& shader = static_cast<const ShaderProgram&>(*clipMaskShader);
    auto& d3dRenderPass = static_cast<RenderPass&>(renderPass);

    const auto& vertices = getTileVertexBuffer();
    const auto& indexes = getTileIndexBuffer();

    static constexpr D3D11_INPUT_ELEMENT_DESC element{
        "A", 0, DXGI_FORMAT_R16G16_SINT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0};
    auto* inputLayout = shader.getInputLayout(getDevice(), util::hash(DXGI_FORMAT_R16G16_SINT), &element, 1);
    if (!inputLayout) {
        return false;
    }

    if (!clipMaskUniformBuffer) {
        clipMaskUniformBuffer.emplace(
            createBuffer(nullptr, sizeof(shaders::ClipUBO), D3D11_BIND_CONSTANT_BUFFER, /*dynamic=*/true));
    }

    d3dRenderPass.setShaders(shader.getVertexShader(), shader.getPixelShader());
    d3dRenderPass.setInputLayout(inputLayout);
    d3dRenderPass.setPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    d3dRenderPass.setVertexBuffer(0, vertices.get(), sizeof(int16_t) * 2);
    d3dRenderPass.setIndexBuffer(indexes.get());
    d3dRenderPass.setBlendState(getBlendState(gfx::ColorMode::disabled()));
    d3dRenderPass.setRasterizerState(getRasterizerState(gfx::CullFaceMode::disabled()));
    d3dRenderPass.setScissorRect(0, 0, 0, 0);
    d3dRenderPass.setDepthRange(clipMaskDepthMode.range);
    d3dRenderPass.setConstantBuffer(shaders::idClippingMaskUBO, clipMaskUniformBuffer->get(), true, false);

    auto* depthStencilState = getDepthStencilState(clipMaskDepthMode, clipMaskStencilMode);
    auto* deviceContext = getDeviceContext();
    for (const auto& tileUBO : tileUBOs) {
        clipMaskUniformBuffer->update(&tileUBO, sizeof(tileUBO), 0);
        d3dRenderPass.setDepthStencilState(depthStencilState, tileUBO.stencil_ref);
        deviceContext->DrawIndexed(6, 0, 0);
    }

    stats.numDrawCalls += static_cast<int>(tileUBOs.size());
    stats.totalDrawCalls += static_cast<int>(tileUBOs.size());
    return true;
}

bool Context::renderGlobeTileClippingMasks(gfx::RenderPass& renderPass,
                                           RenderStaticData& staticData,
                                           const std::vector<gfx::GlobeClipMask>& masks) {
    if (!globeClipMaskShader) {
        globeClipMaskShader = getGenericShader(
            *staticData.shaders, "ClippingMaskProgram", gfx::ProjectionVariant::Globe);
    }
    if (!globeClipMaskShader) {
        return false;
    }

    const auto& shader = static_cast<const ShaderProgram&>(*globeClipMaskShader);
    auto& d3dRenderPass = static_cast<RenderPass&>(renderPass);

    static constexpr D3D11_INPUT_ELEMENT_DESC element{
        "A", 0, DXGI_FORMAT_R16G16_SINT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0};
    auto* inputLayout = shader.getInputLayout(getDevice(), util::hash(DXGI_FORMAT_R16G16_SINT), &element, 1);
    if (!inputLayout) {
        return false;
    }

    if (!globeClipMaskUniformBuffer) {
        globeClipMaskUniformBuffer.emplace(
            createBuffer(nullptr, sizeof(shaders::ProjectionUBO), D3D11_BIND_CONSTANT_BUFFER, /*dynamic=*/true));
    }

    d3dRenderPass.setShaders(shader.getVertexShader(), shader.getPixelShader());
    d3dRenderPass.setInputLayout(inputLayout);
    d3dRenderPass.setPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    d3dRenderPass.setBlendState(getBlendState(gfx::ColorMode::disabled()));
    // The far side of a limb tile projects inside the disc: culled, or it overwrites the tile in front.
    d3dRenderPass.setRasterizerState(getRasterizerState(gfx::CullFaceMode::backCCW()));
    d3dRenderPass.setScissorRect(0, 0, 0, 0);
    d3dRenderPass.setDepthRange(clipMaskDepthMode.range);
    d3dRenderPass.setConstantBuffer(shaders::idProjectionUBO, globeClipMaskUniformBuffer->get(), true, false);

    auto* depthStencilState = getDepthStencilState(clipMaskDepthMode, clipMaskStencilMode);
    auto* deviceContext = getDeviceContext();
    // Each mask is drawn with a border first, then exactly: where a tile meets finer ones, its coarser edge leaves a
    // sliver between the masks that only a neighbor's border covers.
    for (const bool borders : {true, false}) {
        for (const auto& mask : masks) {
            const auto& tile = mask.tile;
            const auto key = std::make_tuple(tile.z, tile.y == 0, tile.y == (1u << tile.z) - 1, borders);
            auto it = globeClipMeshes.find(key);
            if (it == globeClipMeshes.end()) {
                const auto mesh = rawGlobeTileMesh(tile, borders, SubdivisionGranularitySetting::globe().stencil);
                it = globeClipMeshes
                         .emplace(key,
                                  GlobeClipMesh{createBuffer(mesh.vertices.data(),
                                                             mesh.vertices.size(),
                                                             D3D11_BIND_VERTEX_BUFFER,
                                                             false),
                                                createBuffer(mesh.indices.data(),
                                                             mesh.indices.size() * sizeof(uint16_t),
                                                             D3D11_BIND_INDEX_BUFFER,
                                                             false),
                                                static_cast<UINT>(mesh.indices.size())})
                         .first;
            }
            const auto& mesh = it->second;

            globeClipMaskUniformBuffer->update(&mask.projection, sizeof(mask.projection), 0);
            d3dRenderPass.setVertexBuffer(0, mesh.vertices.get(), sizeof(int16_t) * 2);
            d3dRenderPass.setIndexBuffer(mesh.indices.get());
            d3dRenderPass.setDepthStencilState(depthStencilState, mask.stencilRef);
            deviceContext->DrawIndexed(mesh.indexCount, 0, 0);
        }
    }

    stats.numDrawCalls += static_cast<int>(masks.size() * 2);
    stats.totalDrawCalls += static_cast<int>(masks.size() * 2);
    return true;
}

} // namespace d3d11
} // namespace mln
