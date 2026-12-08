add_library(
    mbgl-windows-control STATIC
    ${CMAKE_CURRENT_LIST_DIR}/map_view.cpp
)

target_include_directories(
    mbgl-windows-control
    PUBLIC ${CMAKE_CURRENT_LIST_DIR}
    PRIVATE ${PROJECT_SOURCE_DIR}/src
)

target_link_libraries(
    mbgl-windows-control
    PRIVATE mbgl-compiler-options
    PUBLIC mbgl-core mbgl-telegram dxgi d3d11
)

# The library a host loads: the view behind a C ABI, with everything it needs linked in.
add_library(
    maplibre SHARED
    ${CMAKE_CURRENT_LIST_DIR}/maplibre_capi.cpp
)

target_compile_definitions(maplibre PRIVATE MLN_CAPI_EXPORTS)
target_link_libraries(maplibre PRIVATE mbgl-compiler-options mbgl-windows-control)

# The demo needs a window and DirectComposition, which the app container does not have.
if(NOT CMAKE_SYSTEM_NAME STREQUAL "WindowsStore")
    add_executable(
        mbgl-windows-control-demo
        ${CMAKE_CURRENT_LIST_DIR}/demo.cpp
    )

    target_link_libraries(
        mbgl-windows-control-demo
        PRIVATE mbgl-compiler-options mbgl-windows-control dcomp
    )
endif()
