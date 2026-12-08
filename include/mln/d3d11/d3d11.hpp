#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <d3d11_1.h>
#include <wrl/client.h>

namespace mln {
namespace d3d11 {

template <class T>
using ComPtr = Microsoft::WRL::ComPtr<T>;

} // namespace d3d11
} // namespace mln
