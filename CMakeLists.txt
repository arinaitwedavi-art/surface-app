cmake_minimum_required(VERSION 3.22)

project(IvoryHost VERSION 0.1.0 LANGUAGES C CXX)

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

juce_add_gui_app(IvoryHost
    PRODUCT_NAME "Ivory Host"
    COMPANY_NAME "Ivory Host"
    VERSION "0.1.0"
    BUNDLE_ID "app.ivoryhost.host"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/ivory-host.ico"
)

target_sources(IvoryHost PRIVATE
    src/Main.cpp
    src/Engine.cpp
    src/UI.cpp
)

target_include_directories(IvoryHost PRIVATE src)

target_compile_definitions(IvoryHost PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_ASIO=1
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_VST=0
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_PLUGINHOST_LV2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_APPLICATION_NAME_STRING="Ivory Host"
    JUCE_APPLICATION_VERSION_STRING="0.1.0"
)

target_link_libraries(IvoryHost PRIVATE
    juce::juce_audio_utils
    juce::juce_audio_devices
    juce::juce_audio_processors
    juce::juce_audio_formats
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
)
