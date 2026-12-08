#pragma once

#include "glfw_backend.hpp"

#include <mln/d3d11/renderer_backend.hpp>
#include <mln/gfx/renderable.hpp>

struct GLFWwindow;

class GLFWD3D11Backend final : public GLFWBackend, public mln::d3d11::RendererBackend, public mln::gfx::Renderable {
public:
    GLFWD3D11Backend(GLFWwindow*, bool capFrameRate);
    ~GLFWD3D11Backend() override;

    mln::gfx::RendererBackend& getRendererBackend() override { return *this; }
    mln::Size getFramebufferSize() const override { return getSize(); }
    void setFramebufferSize(mln::Size) override;

    mln::gfx::Renderable& getDefaultRenderable() override { return *this; }

protected:
    void activate() override {}
    void deactivate() override {}
};
