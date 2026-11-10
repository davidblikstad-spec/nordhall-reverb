cmake_minimum_required(VERSION 3.22)

# Statisk MSVC-runtime: pluginen trenger ikke Visual C++ Redistributable på PC-en.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(Nordhall VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(NORDHALL_BUILD_SNAPSHOT "Bygg GUI-snapshot-verktøy (Linux CI)" OFF)
option(NORDHALL_BUILD_PLUGIN "Bygg JUCE-pluginen (VST3 + Standalone) og Nordhall Rack" ON)
set(NORDHALL_ASIO_SDK "" CACHE PATH "Sti til Steinberg ASIO SDK (mappen med common/iasiodrv.h). Valgfri, kun Windows.")

# --- offline-render (ingen JUCE) -----------------------------------------------------------
add_executable(nordhall_render tools/render.cpp)
target_include_directories(nordhall_render PRIVATE dsp)

# --- plugin ----------------------------------------------------------------------------------
if(NORDHALL_BUILD_PLUGIN)
    include(FetchContent)
    FetchContent_Declare(juce
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)

    juce_add_plugin(Nordhall
        COMPANY_NAME "David Blikstad"
        PLUGIN_MANUFACTURER_CODE Dblk
        PLUGIN_CODE Nrdh
        FORMATS VST3 Standalone
        PRODUCT_NAME "Nordhall"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        VST3_CATEGORIES Fx Reverb
        COPY_PLUGIN_AFTER_BUILD FALSE)

    target_sources(Nordhall PRIVATE plugin/PluginProcessor.cpp plugin/PluginEditor.cpp)
    target_include_directories(Nordhall PRIVATE dsp plugin)
    target_compile_definitions(Nordhall PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(Nordhall
        PRIVATE juce::juce_audio_utils
        PUBLIC juce::juce_recommended_config_flags
               juce::juce_recommended_lto_flags
               juce::juce_recommended_warning_flags)

    # --- Nordhall Rack: frittstående VST3-vert, 10 kanaler ---------------------------------
    juce_add_gui_app(NordhallRack
        PRODUCT_NAME "Nordhall Rack"
        COMPANY_NAME "David Blikstad"
        VERSION 0.1.0)
    target_sources(NordhallRack PRIVATE rack/Main.cpp rack/RackEngine.cpp)
    target_include_directories(NordhallRack PRIVATE rack)
    target_compile_definitions(NordhallRack PRIVATE
        JUCE_PLUGINHOST_VST3=1
        JUCE_PLUGINHOST_AU=0
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)
    target_link_libraries(NordhallRack
        PRIVATE juce::juce_audio_utils
        PUBLIC juce::juce_recommended_config_flags
               juce::juce_recommended_lto_flags
               juce::juce_recommended_warning_flags)

    # --- GUI-snapshot (renderer editoren til PNG uten vert) ----------------------------------
    if(NORDHALL_BUILD_SNAPSHOT)
        juce_add_console_app(NordhallSnapshot PRODUCT_NAME "NordhallSnapshot")
        target_sources(NordhallSnapshot PRIVATE tools/snapshot.cpp plugin/PluginProcessor.cpp plugin/PluginEditor.cpp)
        target_include_directories(NordhallSnapshot PRIVATE dsp plugin)
        target_compile_definitions(NordhallSnapshot PRIVATE
            JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="Nordhall")
        target_link_libraries(NordhallSnapshot
            PRIVATE juce::juce_audio_processors juce::juce_gui_extra
            PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    endif()

    # --- ASIO (Steinberg ASIO SDK, GPLv3-lisens) --------------------------------------------
    if(WIN32 AND NORDHALL_ASIO_SDK)
        file(TO_CMAKE_PATH "${NORDHALL_ASIO_SDK}" _asio)
        if(EXISTS "${_asio}/common/iasiodrv.h")
            message(STATUS "ASIO-støtte: PÅ (${_asio})")
            foreach(t Nordhall NordhallRack)
                target_compile_definitions(${t} PRIVATE JUCE_ASIO=1)
                target_include_directories(${t} PRIVATE "${_asio}/common")
            endforeach()
        else()
            message(WARNING "Fant ikke ${_asio}/common/iasiodrv.h - bygger uten ASIO")
        endif()
    endif()
endif()
