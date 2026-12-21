cmake_minimum_required(VERSION 3.22)

project(Surface VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# static CRT: the shipped Surface.exe needs no VC++ redistributable
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# source files carry UTF-8 text (·, etc); without this MSVC reads them as the
# system codepage and every non-ASCII character renders as mojibake
if (MSVC)
    add_compile_options(/utf-8)
endif()

include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.13
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

# use a PNG source for the Windows executable icon; a bare .ico is not enough
# juceaide builds the Windows .ico from a PNG/JPEG source; a bare 32px .ico
# gives it nothing to work with, so a PNG is what we feed it.
set(SURFACE_ICON "${CMAKE_CURRENT_SOURCE_DIR}/assets/surface-mark.png")
set(SURFACE_ICON_ARGS "")

if (EXISTS "${SURFACE_ICON}")
    set(SURFACE_ICON_ARGS ICON_BIG "${SURFACE_ICON}")
endif()

juce_add_gui_app(Surface
    PRODUCT_NAME "Surface"
    COMPANY_NAME "Surface"
    VERSION "1.0.0"
    BUNDLE_ID "app.surface.host"
    ${SURFACE_ICON_ARGS}
)

target_sources(Surface PRIVATE
    src/Main.cpp
    src/Engine.cpp
    src/UI.cpp
    src/Theme.cpp
    src/qrcodegen.cpp
    src/Rhythm.cpp
    src/RhythmView.cpp
)

target_include_directories(Surface PRIVATE src)

target_compile_definitions(Surface PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    # ASIO needs the Steinberg ASIO SDK on the build machine. CI provides it;
    # remove this line to build without ASIO.
    JUCE_ASIO=1
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_VST=0
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_PLUGINHOST_LV2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_APPLICATION_NAME_STRING="Surface"
    JUCE_APPLICATION_VERSION_STRING="1.0.0"
)

file(GLOB SURFACE_ICON_SVGS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/*.svg")
list(LENGTH SURFACE_ICON_SVGS SURFACE_ICON_COUNT)
if (SURFACE_ICON_COUNT LESS 1)
    message(FATAL_ERROR "No SVG icons found under assets/icons; refusing to build an iconless app.")
endif()

juce_add_binary_data(SurfaceAssets
    SOURCES
        assets/surface-mark.png
        assets/fonts/LexendDeca.ttf
        assets/rhythm/rhythm_kit.bin
        ${SURFACE_ICON_SVGS}
)

target_link_libraries(Surface PRIVATE
    juce::juce_audio_utils
    juce::juce_audio_devices
    juce::juce_audio_processors
    juce::juce_audio_formats
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
)

if (TARGET SurfaceAssets)
    target_link_libraries(Surface PRIVATE SurfaceAssets)
    target_compile_definitions(Surface PRIVATE SURFACE_HAS_LOGO=1)
endif()

if (WIN32)
    target_link_libraries(Surface PRIVATE dwmapi)
endif()
