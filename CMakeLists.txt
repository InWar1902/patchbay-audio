cmake_minimum_required(VERSION 3.22)
project(PatchbayAudio VERSION 0.10.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Bibliotheques Microsoft integrees au .exe : il marche sur un PC ou rien d'autre n'est installe.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# JUCE est telecharge automatiquement (dans le dossier de build, pas ici).
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.9
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

juce_add_gui_app(PatchbayAudio
    PRODUCT_NAME "Patchbay Audio"
    COMPANY_NAME "Patchbay Audio"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png")

target_sources(PatchbayAudio PRIVATE Source/Main.cpp)

target_compile_definitions(PatchbayAudio PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:PatchbayAudio,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="${CMAKE_PROJECT_VERSION}")

target_link_libraries(PatchbayAudio PRIVATE
    juce::juce_audio_utils
    juce::juce_cryptography
    juce::juce_dsp
    juce::juce_recommended_config_flags)

if(MSVC)
    target_compile_options(PatchbayAudio PRIVATE /utf-8)
endif()
