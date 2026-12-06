cmake_minimum_required(VERSION 3.22)

# Statische MSVC-Runtime: das Plugin braucht kein extra VC++-Redistributable
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Versionsnummer kommt aus der Datei VERSION (wird von release.ps1 hochgezählt)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" APP_VERSION LIMIT_COUNT 1)
string(STRIP "${APP_VERSION}" APP_VERSION)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")

project(VocalCompressor VERSION ${APP_VERSION})

# Nach dem Bauen ins persönliche VST3-Verzeichnis kopieren (kein Admin nötig). Auf GitHub Actions aus.
option(VC_INSTALL_AFTER_BUILD "Plugin nach dem Bauen nach %LOCALAPPDATA%/Programs/Common/VST3 kopieren" ON)

# Test-Build zum Ausprobieren in der DAW vor dem Release (eigener Build-Ordner build-test):
#   cmake -S . -B build-test -A x64 -DPB_TEST_BUILD=ON
# Name mit "(test)", eigener Hersteller-Code Pbts, wird nie installiert. Releases bauen ohne den Schalter.
option(PB_TEST_BUILD "Test-Build: Name mit (test), eigene Plugin-ID" OFF)
set(VC_PRODUCT "FH Vocal Compressor")
set(VC_PLUGIN_NAME "FH Vocal Compressor")
set(VC_MANUFACTURER Vchn)
set(VC_INSTALL ${VC_INSTALL_AFTER_BUILD})
if(PB_TEST_BUILD)
    set(VC_PRODUCT "FH Vocal Compressor (test)")
    set(VC_PLUGIN_NAME "FH Vocal Compressor (test)")
    set(VC_MANUFACTURER Pbts)
    set(VC_INSTALL OFF)
endif()

add_subdirectory(libs/JUCE)
include(design/DesignSystem.cmake)

juce_add_plugin(VocalCompressor
    COMPANY_NAME "Faderhaus"
    PLUGIN_MANUFACTURER_CODE ${VC_MANUFACTURER}
    PLUGIN_CODE Vcmp
    FORMATS VST3
    PRODUCT_NAME "${VC_PRODUCT}"
    PLUGIN_NAME "${VC_PLUGIN_NAME}"
    VST3_CATEGORIES Fx Dynamics
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD ${VC_INSTALL}
    VST3_COPY_DIR "$ENV{LOCALAPPDATA}/Programs/Common/VST3"
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

target_sources(VocalCompressor
    PRIVATE
        Source/Compressor.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/Presets.cpp
        Source/PbPresets.cpp
        Source/PbI18n.cpp
        Source/AluParamControl.cpp
        Source/Strings.cpp)

# Gemeinsames Designsystem (Schrift, Farben, Formen, Icons) + Kontrast-Test
design_system_add(VocalCompressor)
design_system_add_test()
design_system_add_editor_snapshot(VocalCompressor)

target_compile_definitions(VocalCompressor
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)

if(MSVC)
    target_compile_options(VocalCompressor PRIVATE /utf-8)
endif()

target_link_libraries(VocalCompressor
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# --- Prüfung "keine fehlende Übersetzung" (wie pb_add_i18n_test im FH Kit, I18N.md) ---
# Wörterbuch vollständig (Englisch + Deutsch), kein deutscher Text und kein unbekannter Schlüssel in Source/.
juce_add_console_app(VocalCompressorI18nTest PRODUCT_NAME "VocalCompressorI18nTest")
target_sources(VocalCompressorI18nTest PRIVATE Source/Strings.cpp Source/PbI18n.cpp Tests/PbI18nTest.cpp)
target_include_directories(VocalCompressorI18nTest PRIVATE Source)
target_compile_definitions(VocalCompressorI18nTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    PB_I18N_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/Source"
    PB_I18N_STRINGS_FILES="${CMAKE_CURRENT_SOURCE_DIR}/Source/Strings.cpp|${CMAKE_CURRENT_SOURCE_DIR}/Source/PbI18n.cpp")
if(MSVC)
    target_compile_options(VocalCompressorI18nTest PRIVATE /utf-8)
endif()
target_link_libraries(VocalCompressorI18nTest
    PRIVATE
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# --- Messprogramm für den DSP-Kern (Kennlinie, Attack/Release, keine Spruenge) ---
juce_add_console_app(CompressorTest PRODUCT_NAME "CompressorTest")

target_sources(CompressorTest
    PRIVATE
        Source/Compressor.cpp
        Tests/CompressorTest.cpp)

target_compile_definitions(CompressorTest
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)

if(MSVC)
    target_compile_options(CompressorTest PRIVATE /utf-8)
endif()

target_link_libraries(CompressorTest
    PRIVATE
        juce::juce_audio_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
