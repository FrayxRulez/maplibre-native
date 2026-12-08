# Reads Telegram's map releases: tiles from packs, glyph ranges from glyphs.zip, both through the host's reader. It
# needs mbgl-core and nothing of any platform, so every Telegram app links the same one.
add_library(
    mbgl-telegram STATIC
    ${CMAKE_CURRENT_LIST_DIR}/release_source.cpp
)

target_include_directories(
    mbgl-telegram
    PUBLIC ${CMAKE_CURRENT_LIST_DIR}
    PRIVATE ${PROJECT_SOURCE_DIR}/src
)

target_link_libraries(
    mbgl-telegram
    PRIVATE mbgl-compiler-options mbgl-vendor-pmtiles
    PUBLIC mbgl-core
)

# Draws a view of a release folder to a PNG, headless; it needs a platform's headless frontend.
if(NOT MLN_WITH_CORE_ONLY AND CMAKE_SYSTEM_NAME MATCHES "^(Windows|Linux|Darwin)$")
    add_executable(
        mbgl-telegram-render
        ${CMAKE_CURRENT_LIST_DIR}/render.cpp
    )

    target_include_directories(mbgl-telegram-render PRIVATE ${PROJECT_SOURCE_DIR}/src)
    target_link_libraries(
        mbgl-telegram-render
        PRIVATE mbgl-compiler-options mbgl-telegram
    )
endif()
