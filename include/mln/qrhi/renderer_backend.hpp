#pragma once

#include <mln/gfx/renderer_backend.hpp>

#include <rhi/qrhi.h>

#include <memory>
#include <optional>
#include <string>

namespace mln {

class ProgramParameters;

namespace qrhi {

class RendererBackend : public gfx::RendererBackend {
public:
    explicit RendererBackend(std::unique_ptr<QRhi>);
    ~RendererBackend() override;

    void initShaders(gfx::ShaderRegistry&, const ProgramParameters&) override;

    QRhi& getRhi() const { return *rhi; }

    /// Keeps the first failure of a required resource or frame; no frame drawn after it is complete.
    void fail(std::string reason);
    const std::optional<std::string>& getFailure() const { return failure; }

protected:
    std::unique_ptr<gfx::Context> createContext() override;

    std::unique_ptr<QRhi> rhi;

private:
    std::optional<std::string> failure;
};

} // namespace qrhi
} // namespace mln
