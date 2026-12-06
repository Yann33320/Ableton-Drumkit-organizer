cmake_minimum_required(VERSION 3.22)

# Mac : un seul binaire pour Apple Silicon et Intel, compatible macOS 11+.
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")

project(DrumkitOrganizer VERSION 2.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE est téléchargé automatiquement, version figée.
# (Pour utiliser une copie locale : -DFETCHCONTENT_SOURCE_DIR_JUCE=/chemin/vers/JUCE)
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.6
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# Sous Linux (machine de développement uniquement), on ne construit pas l'AU.
if(APPLE)
    set(PLUGIN_FORMATS VST3 AU Standalone)
else()
    set(PLUGIN_FORMATS VST3 Standalone)
endif()

juce_add_plugin(DrumkitOrganizer
    COMPANY_NAME "Yann Pigeonneau"
    BUNDLE_ID "com.yannpigeonneau.drumkitorganizer"
    PLUGIN_MANUFACTURER_CODE Ypgn
    PLUGIN_CODE Dkor
    FORMATS ${PLUGIN_FORMATS}
    PRODUCT_NAME "Drumkit Organizer"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Instrument Sampler
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD FALSE
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

# Le moteur : sans interface, partagé par le plugin et les tests.
set(CORE_SOURCES
    src/core/Fingerprint.cpp
    src/core/DuplicateFinder.cpp
    src/core/Library.cpp
    src/core/Scanner.cpp
    src/core/Classifier.cpp
    src/core/LibraryBuilder.cpp
    src/core/SoundMap.cpp
    src/SelfUpdate.cpp)

set(CORE_DEFINITIONS
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_USE_FLAC=1
    JUCE_USE_OGGVORBIS=1)

target_sources(DrumkitOrganizer
    PRIVATE
        ${CORE_SOURCES}
        src/PluginProcessor.cpp
        src/PreviewPlayer.cpp
        src/AppState.cpp
        src/UpdateChecker.cpp
        src/MainView.cpp
        src/ui/Theme.cpp
        src/ui/WaveformView.cpp
        src/ui/HomePage.cpp
        src/ui/LibraryPage.cpp
        src/ui/DuplicatesPage.cpp
        src/ui/SettingsPage.cpp
        src/ui/SortPage.cpp
        src/ui/MapPage.cpp
        src/ui/JournalPage.cpp
        src/ui/CreateLibraryPanel.cpp)

target_compile_definitions(DrumkitOrganizer
    PUBLIC
        ${CORE_DEFINITIONS}
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(DrumkitOrganizer
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Tests automatiques du moteur : ctest (ou lancer DrumkitOrganizerTests directement).
option(DKO_BUILD_TESTS "Compiler les tests" ON)

if(DKO_BUILD_TESTS)
    enable_testing()
    juce_add_console_app(DrumkitOrganizerTests PRODUCT_NAME "DrumkitOrganizerTests")
    target_sources(DrumkitOrganizerTests PRIVATE ${CORE_SOURCES} tests/CoreTests.cpp)
    target_compile_definitions(DrumkitOrganizerTests PRIVATE ${CORE_DEFINITIONS})
    target_link_libraries(DrumkitOrganizerTests
        PRIVATE
            juce::juce_audio_formats
            juce::juce_dsp
            juce::juce_events
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
    add_test(NAME moteur COMMAND DrumkitOrganizerTests)
endif()
