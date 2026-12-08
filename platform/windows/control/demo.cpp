// Hosts a MapView the way a SwapChainPanel would: its composition swap chain on a DirectComposition visual, with the
// window's thread only forwarding input. Drag to pan, wheel to zoom at the cursor, double-click to zoom in.

#include <local_release.hpp>
#include "map_view.hpp"

#ifndef UNICODE
#define UNICODE
#endif
#include <windows.h>
#include <windowsx.h>
#include <dcomp.h>
#include <wrl/client.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>

using Microsoft::WRL::ComPtr;

namespace {

struct Demo {
    std::unique_ptr<mapcontrol::MapView> map;
    ComPtr<IDCompositionDesktopDevice> device;
    ComPtr<IDCompositionTarget> target;
    ComPtr<IDCompositionVisual2> visual;
    float scale = 1;
    bool dragging = false;
    POINT last{};
};

Demo demo;

void check(HRESULT hr, const char* what) {
    if (FAILED(hr)) {
        throw std::runtime_error(std::string(what) + " failed: " + std::to_string(hr));
    }
}

double dips(int pixels) {
    return pixels / demo.scale;
}

LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_SIZE:
            if (demo.map && wParam != SIZE_MINIMIZED) {
                demo.map->resize(static_cast<uint32_t>(std::lround(dips(LOWORD(lParam)))),
                                 static_cast<uint32_t>(std::lround(dips(HIWORD(lParam)))));
            }
            return 0;

        case WM_LBUTTONDOWN:
            SetCapture(hwnd);
            demo.dragging = true;
            demo.last = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            demo.map->setGestureInProgress(true);
            return 0;

        case WM_MOUSEMOVE:
            if (demo.dragging) {
                const POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                demo.map->moveBy(dips(point.x - demo.last.x), dips(point.y - demo.last.y));
                demo.last = point;
            }
            return 0;

        case WM_LBUTTONUP:
        case WM_CAPTURECHANGED:
            if (demo.dragging) {
                demo.dragging = false;
                demo.map->setGestureInProgress(false);
                if (message == WM_LBUTTONUP) {
                    ReleaseCapture();
                }
            }
            return 0;

        case WM_LBUTTONDBLCLK:
            demo.map->scaleBy(2, dips(GET_X_LPARAM(lParam)), dips(GET_Y_LPARAM(lParam)), true);
            return 0;

        case WM_MOUSEWHEEL: {
            // Wheel coordinates are on the screen, unlike every other mouse message.
            POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            ScreenToClient(hwnd, &point);
            const double notches = GET_WHEEL_DELTA_WPARAM(wParam) / static_cast<double>(WHEEL_DELTA);
            demo.map->scaleBy(std::pow(2.0, notches / 4), dips(point.x), dips(point.y), false);
            return 0;
        }

        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                DestroyWindow(hwnd);
            }
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

const char* option(int argc, char* argv[], const char* name, const char* fallback) {
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], name) == 0) {
            return argv[i + 1];
        }
    }
    return fallback;
}

} // namespace

int main(int argc, char* argv[]) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW windowClass{sizeof(windowClass)};
    windowClass.style = CS_DBLCLKS;
    windowClass.lpfnWndProc = windowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.lpszClassName = L"MapViewDemo";
    RegisterClassExW(&windowClass);

    // No redirection surface: the map is the only content, and it comes through composition.
    const HWND hwnd = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP,
                                      windowClass.lpszClassName,
                                      L"MapView demo",
                                      WS_OVERLAPPEDWINDOW,
                                      CW_USEDEFAULT,
                                      CW_USEDEFAULT,
                                      1024,
                                      768,
                                      nullptr,
                                      nullptr,
                                      instance,
                                      nullptr);
    demo.scale = GetDpiForWindow(hwnd) / 96.0f;

    RECT client{};
    GetClientRect(hwnd, &client);

    mapcontrol::MapViewOptions options;
    options.styleUrl = option(argc, argv, "--style", "");
    options.cachePath = option(argc, argv, "--cache", "cache.sqlite");
    options.longitude = std::atof(option(argc, argv, "-x", "0"));
    options.latitude = std::atof(option(argc, argv, "-y", "0"));
    options.zoom = std::atof(option(argc, argv, "-z", "0"));
    options.width = static_cast<uint32_t>(std::lround(dips(client.right)));
    options.height = static_cast<uint32_t>(std::lround(dips(client.bottom)));
    options.pixelRatio = demo.scale;
    options.assetPath = option(argc, argv, "--assets", "");

    try {
        // --release reads the tiles and glyphs from a release's folder, as the app does, with the style that
        // --style-json names.
        if (const char* style = option(argc, argv, "--style-json", nullptr)) {
            options.styleJson = mln::telegram::readFile(style);
        }
        if (const char* directory = option(argc, argv, "--release", nullptr)) {
            auto local = mln::telegram::localRelease(directory, std::atoi(option(argc, argv, "--delay", "0")));
            options.index = std::move(local.index);
            options.glyphsSize = local.glyphsSize;
            options.reader = std::move(local.reader);
        }

        demo.map = std::make_unique<mapcontrol::MapView>(options);

        check(DCompositionCreateDevice2(nullptr, IID_PPV_ARGS(&demo.device)), "DCompositionCreateDevice2");
        check(demo.device->CreateTargetForHwnd(hwnd, TRUE, &demo.target), "CreateTargetForHwnd");
        check(demo.device->CreateVisual(&demo.visual), "CreateVisual");
        check(demo.visual->SetContent(demo.map->swapChain()), "SetContent");
        check(demo.target->SetRoot(demo.visual.Get()), "SetRoot");
        check(demo.device->Commit(), "Commit");
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }

    ShowWindow(hwnd, SW_SHOW);

    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    demo.visual.Reset();
    demo.target.Reset();
    demo.device.Reset();
    demo.map.reset();
    return 0;
}
