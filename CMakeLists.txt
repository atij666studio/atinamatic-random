cmake_minimum_required(VERSION 3.24)   # $<LINK_LIBRARY:WHOLE_ARCHIVE>
# AtiNAMatiC-Random -- (c) 2026 ATIJ STUDIO -- GNU GPL v3 or later (see LICENSE)
project(AtiNAMatiCRandom VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "" FORCE)

# Static MSVC runtime: the plugin and standalone run on any Windows PC
# without the Visual C++ Redistributable. Must be set before any target.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# AVX2 + FMA makes the amp models' Eigen math faster but the binary then
# refuses to run on pre-2013 CPUs. Off by default for compatibility.
option(RANDOM_AVX2 "Build for AVX2 CPUs" OFF)
if(RANDOM_AVX2)
    add_compile_options($<$<CXX_COMPILER_ID:MSVC>:/arch:AVX2> $<$<AND:$<NOT:$<CXX_COMPILER_ID:MSVC>>,$<NOT:$<BOOL:${APPLE}>>>:-mavx2$<SEMICOLON>-mfma>)
endif()

if(APPLE)
    set(_FORMATS Standalone VST3 AU CLAP)
else()
    set(_FORMATS Standalone VST3 CLAP)
endif()

set(TP "${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty")

# ----- JUCE -----
# The JUCE checkout next to this file (also shared with the ATIJ TOOLS apps), else JUCE 8.0.4 is
# downloaded (CI). Override with -DJUCE_PATH=...
include(FetchContent)
if(NOT DEFINED JUCE_PATH)
    set(JUCE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/JUCE")
endif()
if(EXISTS "${JUCE_PATH}/CMakeLists.txt")
    add_subdirectory("${JUCE_PATH}" "${CMAKE_BINARY_DIR}/JUCE")
else()
    message(STATUS "AtiNAMatiC-Random: JUCE not found at '${JUCE_PATH}' -- fetching JUCE 8.0.4")
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# ============================================================================
#  Amp-model engines (NAMCore and RTNeural vendored under ThirdParty/, see each LICENSE):
#    NAMCore   - official .nam / A2 inference (sdatkinson/NeuralAmpModelerCore)
#    RTNeural  - GuitarML / AIDA-X inference (jatinchowdhury18/RTNeural)
#    amp_engine - Source/engine: loaders + resampler on top of both
# ============================================================================
add_library(NAMCore STATIC
    ${TP}/NAMCore/NAM/activations.cpp
    ${TP}/NAMCore/NAM/container.cpp
    ${TP}/NAMCore/NAM/conv1d.cpp
    ${TP}/NAMCore/NAM/convnet.cpp
    ${TP}/NAMCore/NAM/dsp.cpp
    ${TP}/NAMCore/NAM/get_dsp.cpp
    ${TP}/NAMCore/NAM/linear.cpp
    ${TP}/NAMCore/NAM/lstm.cpp
    ${TP}/NAMCore/NAM/nam_file.cpp
    ${TP}/NAMCore/NAM/ring_buffer.cpp
    ${TP}/NAMCore/NAM/sequential.cpp
    ${TP}/NAMCore/NAM/util.cpp
    ${TP}/NAMCore/NAM/wavenet/a2_fast.cpp
    ${TP}/NAMCore/NAM/wavenet/model.cpp
    ${TP}/NAMCore/NAM/wavenet/slimmable.cpp)
target_include_directories(NAMCore SYSTEM PUBLIC
    "${TP}/NAMCore"
    "${TP}/eigen"
    "${TP}/json"
    "${TP}/json/nlohmann")   # NAM includes a bare "json.hpp"
target_compile_definitions(NAMCore
    PUBLIC  EIGEN_FAST_MATH=1 NAM_ENABLE_A2_FAST NAM_SAMPLE_FLOAT
    PRIVATE $<$<CXX_COMPILER_ID:MSVC>:NOMINMAX WIN32_LEAN_AND_MEAN>)
target_compile_features(NAMCore PUBLIC cxx_std_20)   # required by NAMCore itself
if(NOT MSVC)
    target_compile_options(NAMCore PRIVATE -O3 -Wno-deprecated -Wno-unused-but-set-variable)
endif()

add_library(RTNeural STATIC ${TP}/RTNeural/RTNeural/RTNeural.cpp)
target_include_directories(RTNeural SYSTEM PUBLIC "${TP}/RTNeural")
target_compile_definitions(RTNeural PUBLIC RTNEURAL_NAMESPACE=RTNeural)   # STL backend

add_library(amp_engine STATIC Source/engine/ForeignModel.cpp)
# NAMCore's architectures self-register from file-scope statics; a plain
# static link lets the linker drop those objects and every .nam then fails
# with "No config parser registered for architecture". Link it whole.
target_link_libraries(amp_engine PUBLIC "$<LINK_LIBRARY:WHOLE_ARCHIVE,NAMCore>" RTNeural)
target_compile_options(amp_engine PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/bigobj>)

set_target_properties(NAMCore RTNeural amp_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)

# ============================================================================
#  AtiNAMatiC-Random plugin
# ============================================================================
juce_add_plugin(AtiNAMatiCRandom
    PRODUCT_NAME         "AtiNAMatiC-Random"
    BUNDLE_ID            "com.ati.atinamaticrandom"
    COMPANY_NAME         "ATIJ STUDIO"
    IS_SYNTH             FALSE
    NEEDS_MIDI_INPUT     TRUE
    NEEDS_MIDI_OUTPUT    FALSE
    IS_MIDI_EFFECT       FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    NEEDS_CURL           TRUE      # Linux: TONE3000 (Online Random) goes through libcurl
    PLUGIN_MANUFACTURER_CODE "Ati0"
    PLUGIN_CODE          "NRnd"
    AU_MAIN_TYPE         "kAudioUnitType_MusicEffect"
    VST3_CATEGORIES      "Fx" "Distortion" "Guitar"
    ICON_BIG             "${CMAKE_CURRENT_SOURCE_DIR}/Resources/Random.png"
    ICON_SMALL           "${CMAKE_CURRENT_SOURCE_DIR}/Resources/Random.png"
    FORMATS              ${_FORMATS})

target_sources(AtiNAMatiCRandom PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h
    Source/PluginLookAndFeel.h
    Source/ParamIDs.h
    Source/AmpModel.cpp
    Source/AmpModel.h
    Source/AmpAnalyser.h
    Source/ModelBank.h
    Source/GenreProfile.h
    Source/Randomizer.h
    Source/DspUtil.h
    Source/SimpleEQ.h
    Source/SimpleGate.h
    Source/CabIR.h
    Source/FxBlocks.h
    Source/History.h
    Source/Favorites.h
    Source/Tone3000.h
    Source/OnlineRoller.h
    Source/SecureStore.cpp
    Source/SecureStore.h
    Source/StandaloneApp.cpp
    Source/AtijAudioSettings.h
    Source/RandomSettingsStyle.h)

target_compile_definitions(AtiNAMatiCRandom PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1   # Source/StandaloneApp.cpp: SETTINGS window, no stock Options bar
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    $<$<PLATFORM_ID:Windows>:JUCE_WASAPI=1>
    $<$<PLATFORM_ID:Windows>:JUCE_WASAPI_EXCLUSIVE=1>
    $<$<PLATFORM_ID:Windows>:JUCE_DIRECTSOUND=1>)

# ASIO (Windows standalone): Steinberg's ASIO SDK isn't part of this repository (its licence
# doesn't allow redistributing it). Download it from https://www.steinberg.net/asiosdk and pass
# -DASIO_SDK_PATH=<folder with common/iasiodrv.h> (or set the ASIO_SDK_PATH environment variable,
# or unpack it to ThirdParty/ASIOSDK). Without it the standalone builds without ASIO.
if(WIN32 AND NOT ASIO_SDK_PATH)
    foreach(_cand "$ENV{ASIO_SDK_PATH}" "${TP}/ASIOSDK")
        if(_cand AND EXISTS "${_cand}/common/iasiodrv.h")
            set(ASIO_SDK_PATH "${_cand}")
            break()
        endif()
    endforeach()
endif()
if(WIN32 AND ASIO_SDK_PATH)
    message(STATUS "AtiNAMatiC-Random: ASIO SDK at ${ASIO_SDK_PATH}")
    target_include_directories(AtiNAMatiCRandom PRIVATE "${ASIO_SDK_PATH}/common")
    target_compile_definitions(AtiNAMatiCRandom PRIVATE JUCE_ASIO=1)
elseif(WIN32)
    message(WARNING "AtiNAMatiC-Random: ASIO SDK not found -- the standalone builds without ASIO.")
endif()

target_link_libraries(AtiNAMatiCRandom
    PRIVATE
        amp_engine
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_audio_formats
        juce::juce_dsp
        juce::juce_gui_basics
        juce::juce_gui_extra
        juce::juce_cryptography
        $<$<PLATFORM_ID:Windows>:crypt32>   # DPAPI for the TONE3000 sign-in (SecureStore)
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# CLAP via clap-juce-extensions (MIT): the local checkout, else fetched at the same commit.
if(EXISTS "${TP}/clap-juce-extensions/CMakeLists.txt")
    add_subdirectory("${TP}/clap-juce-extensions" "${CMAKE_BINARY_DIR}/clap-juce-extensions" EXCLUDE_FROM_ALL)
else()
    FetchContent_Declare(clap-juce-extensions
        GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions.git
        GIT_TAG        7adee3a1bd4684d4caa5601100e364abccff4b4d)
    FetchContent_GetProperties(clap-juce-extensions)
    if(NOT clap-juce-extensions_POPULATED)
        FetchContent_Populate(clap-juce-extensions)
        add_subdirectory(${clap-juce-extensions_SOURCE_DIR} ${clap-juce-extensions_BINARY_DIR} EXCLUDE_FROM_ALL)
    endif()
endif()
clap_juce_extensions_plugin(
    TARGET AtiNAMatiCRandom
    CLAP_ID "com.ati.atinamaticrandom"
    CLAP_FEATURES audio-effect guitar distortion)

# Short standalone exe name for readable desktop shortcut (A-Random.exe)
if(TARGET AtiNAMatiCRandom_Standalone)
    set_target_properties(AtiNAMatiCRandom_Standalone PROPERTIES
        OUTPUT_NAME       "A-Random"
        JUCE_PRODUCT_NAME "A-Random")
endif()

if(NOT MSVC)
    target_compile_options(AtiNAMatiCRandom PRIVATE -Wno-unused-parameter -Wno-deprecated-declarations)
endif()

# Offline end-to-end smoke test of the processor (see tests/RandomSmokeTest.cpp).
option(RANDOM_BUILD_TESTS "Build the offline smoke test" OFF)
if(RANDOM_BUILD_TESTS)
    add_executable(RandomSmokeTest tests/RandomSmokeTest.cpp)
    target_link_libraries(RandomSmokeTest PRIVATE AtiNAMatiCRandom)
    target_include_directories(RandomSmokeTest PRIVATE $<TARGET_PROPERTY:AtiNAMatiCRandom,INCLUDE_DIRECTORIES>)
    target_compile_definitions(RandomSmokeTest PRIVATE $<TARGET_PROPERTY:AtiNAMatiCRandom,COMPILE_DEFINITIONS>)
    target_compile_features(RandomSmokeTest PRIVATE cxx_std_20)
endif()
