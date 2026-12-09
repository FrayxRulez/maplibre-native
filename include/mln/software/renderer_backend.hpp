#pragma once

#include <mln/gfx/renderer_backend.hpp>

#include <memory>

namespace mln {

class ProgramParameters;

namespace software {

/// Draws on the CPU: it needs no device, and its context owns everything it draws with.
class RendererBackend : public gfx::RendererBackend {
public:
    explicit RendererBackend(gfx::ContextMode);
    ~RendererBackend() override;

    void initShaders(gfx::ShaderRegistry&, const ProgramParameters&) override;

protected:
    std::unique_ptr<gfx::Context> createContext() override;
};

} // namespace software
} // namespace mln
