#pragma once

#include <string>

namespace mln {
namespace shaders {

/// Shared HLSL: the binding IDs from `shader_defines.hpp` as macros, so a shader can name its slots
/// with `CBUFFER(idFooUBO)`, and the helpers every port of the GL shaders needs.
const std::string& d3d11Prelude();

} // namespace shaders
} // namespace mln
