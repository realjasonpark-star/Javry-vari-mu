cmake_minimum_required(VERSION 3.22)

project(Javry_Vari_Mu VERSION 1.1.0 LANGUAGES C CXX)

# ---------------------------------------------------------------------------
# Build settings
# ---------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# ---------------------------------------------------------------------------
# JUCE 8 (official repository, stable tag 8.0.4)
# ---------------------------------------------------------------------------
include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.4
    GIT_SHALLOW    TRUE
    GIT_PROGRESS   TRUE
)

FetchContent_MakeAvailable(JUCE)

# ---------------------------------------------------------------------------
# Embedded resources (dark-navy brushed-steel rack faceplate, v1.2 1660 x 704 design grid,
# window 830 x 352; DSP unchanged since v1.1.0):
#   - panel_bg.png : dark-navy brushed-steel Javry Vari-Mu v1.2 front panel, built by
#                    tools/build_panel_v12.py (the v1.1 layout moved +126 design px to the
#                    centre of the widened chassis, no stretch): rack slots / screws /
#                    silver Lobster "Jasonpark" 58 px + "VARI-MU M-S COMPRESSOR" (centre
#                    830) / two 70 % warm ivory back-lit VU gain-reduction dials with the
#                    clean 0..16 dB scale (0 = +58 deg, 16 = -58 deg, brown 12..16 dB
#                    zone) + silver "Mid" / "Side" labels / expanded charcoal plate
#                    736 x 582 (x 462..1198) with legends, ticks, ten CNC satin-titanium
#                    knob bodies (pointers erased), four empty toggle slot recesses and
#                    LED sockets / 4 plate screws; all live elements - needles, glass gloss,
#                    engraved silver pointers, chrome balls, LEDs, 18 px value read-outs -
#                    are drawn by the editor)
# ---------------------------------------------------------------------------
juce_add_binary_data(JavryVariMuData
    SOURCES
        Resources/panel_bg.png
)

# ---------------------------------------------------------------------------
# Formats: VST3 everywhere; on macOS (APPLE) also the Audio Unit (AU, .component)
# so macOS builds can ship a Universal Binary VST3 + AU. Windows stays VST3 only.
# ---------------------------------------------------------------------------
set(JP_PLUGIN_FORMATS VST3)
set(JP_MACOS_AU_ARGS)
if(APPLE)
    list(APPEND JP_PLUGIN_FORMATS AU)
    list(APPEND JP_MACOS_AU_ARGS AU_MAIN_TYPE kAudioUnitType_Effect)
endif()

# ---------------------------------------------------------------------------
# Plugin target: Javry Vari-Mu  (build targets: Javry_Vari_Mu_VST3, Javry_Vari_Mu_AU on macOS)
# ---------------------------------------------------------------------------
juce_add_plugin(Javry_Vari_Mu
    COMPANY_NAME             "JasonPark Audio"
    PRODUCT_NAME             "Javry Vari-Mu"
    VERSION                  1.1.0
    BUNDLE_ID                com.jasonparkaudio.javryvarimu
    PLUGIN_MANUFACTURER_CODE Jprk
    PLUGIN_CODE              Jvrm
    DESCRIPTION              "Dedicated M-S mastering variable-bias (vari-mu) tube compressor - M/S matrix (Mid = left path, Side = right path), independent or linked M/S compression, COMPRESS only, remote-cut-off soft-plus tube gain cell driven by a 12AL5 feedback side-chain, 8x linear-phase half-band FIR oversampling, nickel transformer flux + hysteresis + HF loss, Javry Class-A 6-harmonic glue, 100 Hz HP SC, DRY/WET, hard-wire bypass"
    IS_SYNTH                 FALSE
    NEEDS_MIDI_INPUT         FALSE
    NEEDS_MIDI_OUTPUT        FALSE
    IS_MIDI_EFFECT           FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD  FALSE
    FORMATS                  ${JP_PLUGIN_FORMATS} Standalone
    VST3_CATEGORIES          Fx
    ${JP_MACOS_AU_ARGS}
)

target_sources(Javry_Vari_Mu
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/PluginProcessor.h
        Source/PluginEditor.h
        Source/JavryVariMuDsp.h
)

target_compile_features(Javry_Vari_Mu PUBLIC cxx_std_20)

if(MSVC)
    # Source files are UTF-8 (Korean comments / captions); tell MSVC so.
    target_compile_options(Javry_Vari_Mu PRIVATE /utf-8)
endif()

target_compile_definitions(Javry_Vari_Mu
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_STRICT_REFCOUNTEDPOINTER=1
)

target_link_libraries(Javry_Vari_Mu
    PRIVATE
        JavryVariMuData
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

# ---------------------------------------------------------------------------
# Optional: numeric DSP verification (pure C++, no JUCE needed)
#   cmake -B build -DJAVRY_VARI_MU_BUILD_TESTS=ON && cmake --build build --target JavryVariMuDspTest
#   ctest --test-dir build -R JavryVariMuDspTest --output-on-failure
# ---------------------------------------------------------------------------
option(JAVRY_VARI_MU_BUILD_TESTS "Build the Javry Vari-Mu DSP numeric verification test" OFF)
if(JAVRY_VARI_MU_BUILD_TESTS)
    enable_testing()
    add_executable(JavryVariMuDspTest tests/dsp_test.cpp)
    target_include_directories(JavryVariMuDspTest PRIVATE Source)
    target_compile_features(JavryVariMuDspTest PRIVATE cxx_std_20)
    add_test(NAME JavryVariMuDspTest COMMAND JavryVariMuDspTest)
endif()
