# HRIR Convolver - build script
# Build:  see README (macOS / Windows / Linux)
cmake_minimum_required(VERSION 3.22)
project(HRIR_CONVOLVER VERSION 0.7.0)   # bump when the AU changes, so Logic rescans it

# Write build/compile_commands.json so editors (clangd in VS Code) know the include paths.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Pull in JUCE (git submodule in libs/JUCE). This gives us juce_add_plugin().
# On macOS, copy the AU/VST3 into ~/Library/Audio/Plug-Ins after every build, so Logic sees the
# latest version. Off elsewhere (on Windows that folder needs admin rights).
if (APPLE)
    set(HRIR_INSTALL_PLUGIN TRUE)
else()
    set(HRIR_INSTALL_PLUGIN FALSE)
endif()

add_subdirectory(libs/JUCE)
include(cmake/mysofa.cmake)   # reads SOFA HRIR datasets (Task 3)
include(cmake/builtin_hrir.cmake)   # the KU100 set built into the plugin

juce_add_plugin(HRIRConvolver
    COMPANY_NAME "HRIR Convolver"
    BUNDLE_ID com.hrirconvolver.HRIRConvolver
    PLUGIN_MANUFACTURER_CODE Hrir       # 4 chars, at least one upper-case letter
    PLUGIN_CODE Cnv1                    # 4 chars, exactly one upper-case letter
    FORMATS Standalone AU VST3          # Standalone = test app, AU = Logic (macOS only), VST3 = other DAWs
                                        # (JUCE skips AU automatically on Windows and Linux)
    PRODUCT_NAME "HRIR Convolver"
    MICROPHONE_PERMISSION_ENABLED TRUE  # macOS blocks the mic for apps that don't declare this (ignored elsewhere)
    MICROPHONE_PERMISSION_TEXT "Lets the standalone app use the microphone as the sound source."
    # Head-tracking experiment (Standalone only): macOS asks before an app reads the AirPods' motion.
    PLIST_TO_MERGE "<plist><dict><key>NSMotionUsageDescription</key><string>Head-tracking experiment: turns the virtual room with your head (AirPods).</string></dict></plist>"
    COPY_PLUGIN_AFTER_BUILD ${HRIR_INSTALL_PLUGIN})  # macOS: every build installs the AU for Logic

target_sources(HRIRConvolver PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/PluginLookAndFeel.cpp
    Source/RoomView.cpp
    Source/SourceControls.cpp
    Source/LevelMeter.cpp
    Source/TestSource.cpp
    Source/AudioFileLoader.cpp
    Source/Convolver.cpp
    Source/PartitionedConvolver.cpp
    Source/EarlyReflections.cpp
    Source/ReverbTail.cpp
    Source/SofaLoader.cpp
    Source/HeadTrackingLab.cpp)

# Head-tracking experiment: AirPods via Core Motion on macOS, a stub elsewhere.
if (APPLE)
    target_sources(HRIRConvolver PRIVATE Source/HeadTracker.mm)
    target_link_libraries(HRIRConvolver PRIVATE "-framework CoreMotion")
else()
    target_sources(HRIRConvolver PRIVATE Source/HeadTrackerStub.cpp)
endif()

target_compile_features(HRIRConvolver PRIVATE cxx_std_20)

target_compile_definitions(HRIRConvolver PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    # Where the repo is, so file dialogs can start in hrir-data/ and test-data/ (convenience for testing).
    HRIR_PROJECT_DIR="${CMAKE_SOURCE_DIR}")

target_link_libraries(HRIRConvolver
    PRIVATE
        juce::juce_audio_utils          # audio devices, file formats, GUI widgets
        juce::juce_dsp                  # contains juce::dsp::FFT (needed from Task 2 on)
        mysofa                          # reads SOFA HRIR datasets (Task 3, cmake/mysofa.cmake)
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

hrir_use_builtin_set(HRIRConvolver)

# ----------------------------------------------------------------------------
# Unit test: our Convolver vs. direct convolution.
# Run:  cmake --build build --target ConvolverTests && ctest --test-dir build --output-on-failure
juce_add_console_app(ConvolverTests PRODUCT_NAME "ConvolverTests")

target_sources(ConvolverTests PRIVATE
    tests/ConvolverTests.cpp
    Source/Convolver.cpp
    Source/PartitionedConvolver.cpp
    Source/EarlyReflections.cpp
    Source/ReverbTail.cpp
    Source/SofaLoader.cpp)

target_compile_features(ConvolverTests PRIVATE cxx_std_20)
target_compile_definitions(ConvolverTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(ConvolverTests PRIVATE
    juce::juce_dsp
    mysofa
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)

hrir_use_builtin_set(ConvolverTests)

enable_testing()
add_test(NAME convolver COMMAND ConvolverTests ${CMAKE_SOURCE_DIR}/hrir-data/HRIR_CIRC360.sofa)

# CPU benchmark of the audio part (not a test; run it by hand, in a Release build).
juce_add_console_app(Benchmark PRODUCT_NAME "Benchmark")
target_sources(Benchmark PRIVATE
    tools/Benchmark.cpp
    Source/Convolver.cpp
    Source/PartitionedConvolver.cpp
    Source/EarlyReflections.cpp
    Source/ReverbTail.cpp
    Source/SofaLoader.cpp)
target_compile_features(Benchmark PRIVATE cxx_std_20)
target_compile_definitions(Benchmark PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(Benchmark PRIVATE
    juce::juce_dsp
    mysofa
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags)
hrir_use_builtin_set(Benchmark)
set_target_properties(Benchmark PROPERTIES EXCLUDE_FROM_ALL TRUE)   # build only on request
