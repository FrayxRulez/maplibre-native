# The app container has no libuv and no curl, so its build runs the event loop on the standard library and has
# no HTTP client.
if(CMAKE_SYSTEM_NAME STREQUAL "WindowsStore")
    set(_MLN_LIBUV_DEFAULT OFF)
else()
    set(_MLN_LIBUV_DEFAULT ON)
endif()
option(MLN_WITH_LIBUV "Run the event loop on libuv and fetch over curl" ${_MLN_LIBUV_DEFAULT})
unset(_MLN_LIBUV_DEFAULT)
option(MLN_WITH_WINSQLITE "Use the SQLite built into Windows instead of the vendored one" ${MSVC})

if(MSVC)
    if(MLN_WITH_EGL)
        set(_RENDERER EGL)
    elseif(MLN_WITH_VULKAN OR MLN_WITH_D3D11)
        set(_RENDERER Vulkan)
    else()
        set(_RENDERER OpenGL)
    endif()

    if(NOT MLN_USE_BUILTIN_ICU)
        set(WITH_ICU -With-ICU)
    endif()

    # The vendor script installs desktop-only ports; the app container's image libraries are installed separately.
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "WindowsStore")
        execute_process(COMMAND powershell -ExecutionPolicy Bypass -File ${CMAKE_CURRENT_LIST_DIR}/Get-VendorPackages.ps1 -Triplet ${VCPKG_TARGET_TRIPLET} -Renderer ${_RENDERER} ${WITH_ICU})
    endif()
    unset(_RENDERER)

    add_compile_definitions(NOMINMAX GHC_WIN_DISABLE_WSTRING_STORAGE_TYPE)

    # What Visual Studio's app container projects set, so desktop-only APIs fail to compile or link here too.
    if(CMAKE_SYSTEM_NAME STREQUAL "WindowsStore")
        add_compile_definitions(WINAPI_FAMILY=WINAPI_FAMILY_APP __WRL_NO_DEFAULT_LIB__)
        add_link_options(
            $<$<OR:$<STREQUAL:$<TARGET_PROPERTY:TYPE>,EXECUTABLE>,$<STREQUAL:$<TARGET_PROPERTY:TYPE>,SHARED_LIBRARY>>:/APPCONTAINER>
        )
    endif()

    target_compile_options(
        mbgl-compiler-options
        INTERFACE
            /MP
    )

    if(MLN_WITH_LIBUV)
        find_package(CURL REQUIRED)
        find_package(libuv REQUIRED)
        find_path(LIBUV_INCLUDE_DIRS uv.h)
    endif()
    find_package(ICU OPTIONAL_COMPONENTS i18n uc)
    find_package(JPEG REQUIRED)
    find_package(PNG REQUIRED)
    find_package(WebP REQUIRED)
elseif(DEFINED ENV{MSYSTEM})
    set(MSYS 1)
    set(CMAKE_FIND_LIBRARY_SUFFIXES ".a")
    set(BUILD_SHARED_LIBS OFF)
    set(CMAKE_EXE_LINKER_FLAGS "-static")

    add_compile_definitions(WIN32 GHC_WIN_DISABLE_WSTRING_STORAGE_TYPE)

    find_package(ICU OPTIONAL_COMPONENTS i18n uc data)
    find_package(JPEG REQUIRED)
    find_package(PNG REQUIRED)
    find_package(PkgConfig REQUIRED)

    pkg_search_module(WEBP libwebp REQUIRED)
    pkg_search_module(LIBUV libuv REQUIRED)
    pkg_search_module(CURL libcurl REQUIRED)
else()
    message(FATAL_ERROR "Unsupported build system: " ${CMAKE_SYSTEM_NAME})
endif()

target_sources(
    mbgl-core
    PRIVATE
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/gfx/headless_backend.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/gfx/headless_frontend.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/i18n/collator.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/i18n/number_format.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/layermanager/layer_manager.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/platform/time.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/storage/asset_file_source.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/storage/database_file_source.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/storage/file_source_manager.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/storage/file_source_request.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/storage/local_file_request.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/storage/local_file_source.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/storage/mbtiles_file_source.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/storage/main_resource_loader.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/storage/offline.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/storage/offline_database.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/storage/offline_download.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/storage/online_file_source.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/storage/$<IF:$<BOOL:${MLN_WITH_PMTILES}>,pmtiles_file_source.cpp,pmtiles_file_source_stub.cpp>
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/storage/sqlite3.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/text/bidi.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/text/local_glyph_rasterizer.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/util/compression.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/util/filesystem.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/util/i18n.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/util/image.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/util/jpeg_reader.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/util/webp_reader.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/util/logging_stderr.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/util/monotonic_timer.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/util/png_reader.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/util/png_writer.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/util/string_stdlib.cpp
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/util/utf.cpp
        ${PROJECT_SOURCE_DIR}/platform/windows/src/thread.cpp
        ${PROJECT_SOURCE_DIR}/platform/windows/src/thread_local.cpp
)

if(MLN_WITH_LIBUV)
    target_sources(
        mbgl-core
        PRIVATE
            ${PROJECT_SOURCE_DIR}/platform/default/src/mln/storage/http_file_source.cpp
            ${PROJECT_SOURCE_DIR}/platform/default/src/mln/util/async_task.cpp
            ${PROJECT_SOURCE_DIR}/platform/default/src/mln/util/run_loop.cpp
            ${PROJECT_SOURCE_DIR}/platform/default/src/mln/util/timer.cpp
    )
else()
    target_sources(
        mbgl-core
        PRIVATE
            ${PROJECT_SOURCE_DIR}/platform/windows/src/http_file_source_stub.cpp
            ${PROJECT_SOURCE_DIR}/platform/windows/src/run_loop.cpp
    )
endif()

target_compile_definitions(
    mbgl-core
    PRIVATE
        CURL_STATICLIB
        USE_STD_FILESYSTEM
)

if(MLN_WITH_OPENGL)
    target_sources(
        mbgl-core
        PRIVATE
            ${PROJECT_SOURCE_DIR}/platform/default/src/mln/gl/headless_backend.cpp
    )
endif()

if(MLN_WITH_EGL)
    if(MSVC)
        find_package(unofficial-angle CONFIG REQUIRED)

        target_link_libraries(
            mbgl-core
            PRIVATE
                unofficial::angle::libEGL
                unofficial::angle::libGLESv2
        )
    elseif(MSYS)
        pkg_search_module(EGL angleproject REQUIRED)

        target_link_libraries(
            mbgl-core
            PRIVATE
                ${EGL_LIBRARIES}
        )
    endif()

    target_sources(
        mbgl-core
        PRIVATE
            ${PROJECT_SOURCE_DIR}/platform/windows/src/headless_backend_egl.cpp
            ${PROJECT_SOURCE_DIR}/platform/windows/src/gl_functions.cpp
    )
    target_compile_definitions(
        mbgl-core
        PRIVATE
            KHRONOS_STATIC
    )
elseif(MLN_WITH_D3D11)
    target_sources(
        mbgl-core
        PRIVATE
            ${PROJECT_SOURCE_DIR}/platform/default/src/mln/d3d11/headless_backend.cpp
    )
    target_link_libraries(
        mbgl-core
        PRIVATE
            d3d11
            dxgi
            d3dcompiler
            delayimp
    )
    # Shaders load from the precompiled table, so the compiler is only needed for a shader missing from it.
    target_link_options(mbgl-core INTERFACE /DELAYLOAD:d3dcompiler_47.dll)
elseif(MLN_WITH_VULKAN)
    target_include_directories(
         mbgl-core
         PRIVATE
            ${PROJECT_SOURCE_DIR}/vendor/Vulkan-Headers/include
    )
    target_sources(
        mbgl-core
        PRIVATE
            ${PROJECT_SOURCE_DIR}/platform/default/src/mln/vulkan/headless_backend.cpp
    )
else()
    find_package(OpenGL REQUIRED)
    target_sources(
        mbgl-core
        PRIVATE
            ${PROJECT_SOURCE_DIR}/platform/windows/src/headless_backend_wgl.cpp
    )
    target_compile_definitions(
        mbgl-core
        PRIVATE
            KHRONOS_STATIC
    )
    target_link_libraries(
        mbgl-core
        PRIVATE
            OpenGL::GL
    )
endif()

if (DEFINED ENV{CI})
    message("Building for CI")
    target_compile_definitions(
        mbgl-core
        PRIVATE
            CI_BUILD=1
    )
endif()

# FIXME: Should not be needed, but now needed by node because of the headless frontend.
target_include_directories(
    mbgl-core
    PUBLIC ${PROJECT_SOURCE_DIR}/platform/default/include
    PRIVATE
        ${PROJECT_SOURCE_DIR}/platform/windows/include
        ${CURL_INCLUDE_DIRS}
        ${JPEG_INCLUDE_DIRS}
        ${LIBUV_INCLUDE_DIRS}
        ${WEBP_INCLUDE_DIRS}
)

include(${PROJECT_SOURCE_DIR}/vendor/nunicode.cmake)
if(MLN_WITH_WINSQLITE)
    target_include_directories(mbgl-core BEFORE PRIVATE ${PROJECT_SOURCE_DIR}/platform/windows/winsqlite)
    target_link_libraries(mbgl-core PRIVATE winsqlite3)
else()
    include(${PROJECT_SOURCE_DIR}/vendor/sqlite.cmake)
    target_link_libraries(mbgl-core PRIVATE mbgl-vendor-sqlite)
endif()

if(NOT ${ICU_FOUND} OR "${ICU_VERSION}" VERSION_LESS 62.0 OR MLN_USE_BUILTIN_ICU)
    message(STATUS "ICU not found, too old or MLN_USE_BUILTIN_ICU requestd, using builtin.")

    set(MLN_USE_BUILTIN_ICU TRUE)
    include(${PROJECT_SOURCE_DIR}/vendor/icu.cmake)

    set_source_files_properties(
        ${PROJECT_SOURCE_DIR}/platform/default/src/mln/i18n/number_format.cpp
        PROPERTIES
        COMPILE_DEFINITIONS
        MBGL_USE_BUILTIN_ICU
    )

    target_compile_definitions(
        mbgl-vendor-icu
        PRIVATE
            U_STATIC_IMPLEMENTATION
    )

    target_include_directories(
        mbgl-core
        BEFORE
        PRIVATE
            ${PROJECT_SOURCE_DIR}/vendor/icu/include
    )
elseif(MSYS)
    target_compile_definitions(
        mbgl-core
        PRIVATE
            U_STATIC_IMPLEMENTATION
    )
endif()

if(MSVC AND MLN_WITH_LIBUV)
    target_link_libraries(
        mbgl-core
        PRIVATE
            ${CURL_LIBRARIES}
    )
elseif(MSYS)
    target_link_libraries(
        mbgl-core
        PRIVATE
            ${CURL_STATIC_LIBRARIES}
    )
endif()

target_link_libraries(
    mbgl-core
    PRIVATE
        ${JPEG_LIBRARIES}
        ${WEBP_LIBRARIES}
        $<$<NOT:$<BOOL:${MLN_USE_BUILTIN_ICU}>>:ICU::i18n>
        $<$<NOT:$<BOOL:${MLN_USE_BUILTIN_ICU}>>:ICU::uc>
        $<$<NOT:$<BOOL:${MLN_USE_BUILTIN_ICU}>>:ICU::data>
        $<$<BOOL:${MLN_USE_BUILTIN_ICU}>:mbgl-vendor-icu>
        PNG::PNG
        mbgl-vendor-nunicode
)

add_subdirectory(${PROJECT_SOURCE_DIR}/bin)
add_subdirectory(${PROJECT_SOURCE_DIR}/expression-test)
if(MLN_WITH_GLFW)
    add_subdirectory(${PROJECT_SOURCE_DIR}/platform/glfw)
endif()
if(MLN_WITH_D3D11 AND MLN_WITH_TELEGRAM)
    add_subdirectory(${PROJECT_SOURCE_DIR}/platform/windows/control)
endif()
if(MLN_WITH_NODE)
    add_subdirectory(${PROJECT_SOURCE_DIR}/platform/node)
elseif(MSVC AND MLN_WITH_LIBUV)
    target_link_libraries(
        mbgl-core
        PRIVATE
            $<IF:$<TARGET_EXISTS:libuv::uv_a>,libuv::uv_a,libuv::uv>
    )
elseif(MSYS)
    target_link_libraries(
        mbgl-core
        PRIVATE
            ${LIBUV_LIBRARIES}
    )
endif()

add_executable(
    mbgl-test-runner
    ${PROJECT_SOURCE_DIR}/platform/default/src/mln/test/main.cpp
)

target_compile_definitions(
    mbgl-test-runner
    PRIVATE
        MBGL_BUILDING_LIB
        WORK_DIRECTORY=${PROJECT_SOURCE_DIR}
)

if (DEFINED ENV{CI})
    target_compile_definitions(
        mbgl-test-runner
        PRIVATE
            CI_BUILD=1
    )
endif()

target_include_directories(
    mbgl-test-runner
    PRIVATE
        ${PROJECT_SOURCE_DIR}/platform/windows/include
)

target_link_libraries(
    mbgl-test-runner
    PRIVATE
        mbgl-compiler-options
        $<LINK_LIBRARY:WHOLE_ARCHIVE,mbgl-test>
)

if(MSVC AND MLN_WITH_LIBUV)
    target_link_libraries(
        mbgl-test-runner
        PRIVATE
            $<IF:$<TARGET_EXISTS:libuv::uv_a>,libuv::uv_a,libuv::uv>
    )
endif()

add_executable(
    mbgl-benchmark-runner
    ${PROJECT_SOURCE_DIR}/platform/default/src/mln/benchmark/main.cpp
)

target_link_libraries(
    mbgl-benchmark-runner
    PRIVATE
        mbgl-compiler-options
        $<LINK_LIBRARY:WHOLE_ARCHIVE,mbgl-benchmark>
)

if(MSVC AND MLN_WITH_LIBUV)
    target_link_libraries(
        mbgl-benchmark-runner
        PRIVATE
            $<IF:$<TARGET_EXISTS:libuv::uv_a>,libuv::uv_a,libuv::uv>
    )
endif()

add_executable(
    mbgl-render-test-runner
    ${PROJECT_SOURCE_DIR}/platform/default/src/mln/render-test/main.cpp
)

target_link_libraries(
    mbgl-render-test-runner
    PRIVATE
        mbgl-compiler-options
        mbgl-render-test
)

if(MSVC AND MLN_WITH_LIBUV)
    target_link_libraries(
        mbgl-render-test-runner
        PRIVATE
            $<IF:$<TARGET_EXISTS:libuv::uv_a>,libuv::uv_a,libuv::uv>
    )
endif()

if(MSVC AND MLN_WITH_LIBUV)
    target_link_libraries(
        mbgl-expression-test
        PRIVATE
            $<IF:$<TARGET_EXISTS:libuv::uv_a>,libuv::uv_a,libuv::uv>
    )
endif()

# Disable benchmarks in CI as they run in VM environment
if(NOT DEFINED ENV{CI})
    add_test(NAME mbgl-benchmark-runner COMMAND mbgl-benchmark-runner WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
endif()
add_test(NAME mbgl-test-runner COMMAND mbgl-test-runner WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})

install(TARGETS mbgl-render-test-runner RUNTIME DESTINATION bin)
