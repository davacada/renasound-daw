cmake_minimum_required(VERSION 3.22)

project(Renasound VERSION 0.50.0 LANGUAGES C CXX)

# limón con sal: the session musician (the window is added to the app only)
set(LCS_CORE Source/LimonConSal/LcsSession.cpp Source/LimonConSal/LcsPerformance.cpp Source/LimonConSal/LcsDirection.cpp Source/LimonConSal/LcsCompose.cpp Source/LimonConSal/LcsTransform.cpp Source/LimonConSal/LcsPerform.cpp Source/LimonConSal/LcsPhrase.cpp Source/LimonConSal/LcsPiano.cpp Source/LimonConSal/LcsEvaluate.cpp Source/LimonConSal/LcsRemote.cpp)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(APPLE)
    # Build one app that runs natively on both Apple Silicon and Intel Macs
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "" FORCE)
endif()

# ---- JUCE ------------------------------------------------------------------
# Uses a local copy in ./JUCE if you have one, otherwise downloads it once.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        9.0.5
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# ---- Images baked into the app ---------------------------------------------
set(RENASOUND_BUILD_NUMBER 0 CACHE STRING "Build number, set by CI; the updater compares it with GitHub's")

juce_add_binary_data(RenasoundAssets SOURCES Resources/logo_mark.png Resources/RenasoundDocument.ico Resources/RecordedInstruments.zip Resources/Fonts/InstrumentSans-Regular.ttf Resources/Fonts/InstrumentSans-SemiBold.ttf Resources/Fonts/InstrumentSans-Bold.ttf Resources/Fonts/InstrumentSans-BoldItalic.ttf)

# ---- Shared settings for the app and the test --------------------------------
set(RENASOUND_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_PLUGINHOST_VST3=1      # third-party VST3 plugins (Mac + Windows)
    JUCE_PLUGINHOST_AU=1)       # Audio Units (Mac only, ignored elsewhere)

set(RENASOUND_MODULES
    juce::juce_audio_basics
    juce::juce_audio_devices
    juce::juce_audio_formats
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_gui_extra)

# ---- The app ----------------------------------------------------------------
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/Resources/DocumentTypes.plist" RENASOUND_DOCUMENT_PLIST)
juce_add_gui_app(Renasound
    PRODUCT_NAME            "RENASOUND"
    COMPANY_NAME            "RENASOUND"
    BUNDLE_ID               "com.renasound.daw"
    VERSION                 ${PROJECT_VERSION}
    ICON_BIG                "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png"
    # .renasound files get their own icon and open in RENASOUND (macOS; Windows registers itself at startup)
    PLIST_TO_MERGE          "${RENASOUND_DOCUMENT_PLIST}"
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "RENASOUND needs your microphone to record audio tracks.")

juce_generate_juce_header(Renasound)

if(APPLE)
    enable_language(OBJCXX)
    target_sources(Renasound PRIVATE Resources/RenasoundDocument.icns Source/MacWindowWatch.mm)
    set_source_files_properties(Resources/RenasoundDocument.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
endif()

target_sources(Renasound PRIVATE
    Source/Main.cpp
    Source/MacWindowWatchOther.cpp
    Source/Model.cpp
    Source/Effects.cpp
    Source/StudioEq.cpp
    Source/Devices.cpp
    Source/Faceplates.cpp
    Source/ClipOps.cpp
    Source/SynthFx.cpp
    Source/Fx2.cpp
    Source/Fx3.cpp
    Source/MultiSampler.cpp
    Source/Keys.cpp
    Source/Fx4.cpp
    Source/Fx5.cpp
    Source/Fx6.cpp
    Source/Prism.cpp
    Source/Characters.cpp
    Source/Boom.cpp
    Source/FactoryPresets.cpp
    Source/DrumPatterns.cpp
    Source/UI/GearKit.cpp
    Source/Export.cpp
    Source/UI/MixdownPanel.cpp
    Source/Updater.cpp
    Source/Pitch.cpp
    Source/Drums.cpp
    Source/MixcraftImport.cpp
    Source/SoundMatch.cpp Source/FxMatch.cpp Source/BleedRemover.cpp Source/Sugar/SugarAnalysis.cpp Source/Sugar/SugarPlan.cpp Source/Sugar/SugarBalance.cpp Source/Sugar/SugarIntent.cpp Source/Sugar/SugarSandbox.cpp Source/Sugar/SugarGenre.cpp Source/Sugar/SugarLocal.cpp Source/Sugar/SugarClean.cpp Source/Sugar/SugarMix.cpp Source/Sugar/SugarMaster.cpp Source/Sugar/SugarRefine.cpp Source/Sugar/SugarEvaluate.cpp ${LCS_CORE} Source/Sugar/SugarWindow.cpp Source/LimonConSal/LcsLook.cpp Source/LimonConSal/LcsWindow.cpp Source/LimonConSal/LcsCredentials.cpp
    Source/SoundReplace.cpp
    Source/Score.cpp
    Source/MidiImport.cpp
    Source/AudioFit.cpp
    Source/SoundInstrument.cpp
    Source/RecordedInstruments.cpp
    Source/AbletonImport.cpp
    Source/AudioEngine.cpp
    Source/MainComponent.cpp
    Source/UI/TimelineView.cpp
    Source/UI/PianoRoll.cpp
    Source/UI/ScoreView.cpp
    Source/UI/MixerView.cpp
    Source/UI/LibraryPanel.cpp
    Source/UI/DeviceWindow.cpp
    Source/UI/PitchEditor.cpp)

target_include_directories(Renasound PRIVATE Source)

# the sources are UTF-8 (accented words in literals): tell MSVC so
if (MSVC)
    target_compile_options(Renasound PRIVATE /utf-8)
endif()
# limón con sal. keeps API keys in the macOS Keychain (Security framework) / Windows Credential Manager (Advapi32)
if (APPLE)
    target_link_libraries(Renasound PRIVATE "-framework Security")
elseif (WIN32)
    target_link_libraries(Renasound PRIVATE Advapi32)
endif()

target_compile_definitions(Renasound PRIVATE
    ${RENASOUND_DEFINITIONS}
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:Renasound,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:Renasound,JUCE_VERSION>"
    RENASOUND_BUILD_NUMBER=${RENASOUND_BUILD_NUMBER})

target_link_libraries(Renasound
    PRIVATE
        RenasoundAssets
        ${RENASOUND_MODULES}
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---- Optional headless test (cmake -DRENASOUND_TESTS=ON) --------------------
option(RENASOUND_TESTS "Build the headless render test" OFF)
if(RENASOUND_TESTS)
    juce_add_console_app(RenderTest PRODUCT_NAME "RenderTest")
    juce_generate_juce_header(RenderTest)
    target_sources(RenderTest PRIVATE Tests/RenderTest.cpp Tests/LcsTest.cpp Tests/FeatureTest.cpp Tests/SugarTest.cpp Source/Model.cpp Source/Effects.cpp Source/StudioEq.cpp Source/Devices.cpp Source/Faceplates.cpp Source/ClipOps.cpp Source/SynthFx.cpp Source/Fx2.cpp Source/Fx3.cpp Source/MultiSampler.cpp Source/Keys.cpp Source/Fx4.cpp Source/Fx5.cpp Source/Fx6.cpp Source/Prism.cpp Source/Characters.cpp Source/Boom.cpp Source/FactoryPresets.cpp Source/DrumPatterns.cpp Source/UI/GearKit.cpp Source/Export.cpp Source/Pitch.cpp Source/Drums.cpp Source/MixcraftImport.cpp Source/SoundMatch.cpp Source/FxMatch.cpp Source/BleedRemover.cpp Source/Sugar/SugarAnalysis.cpp Source/Sugar/SugarPlan.cpp Source/Sugar/SugarBalance.cpp Source/Sugar/SugarIntent.cpp Source/Sugar/SugarSandbox.cpp Source/Sugar/SugarGenre.cpp Source/Sugar/SugarLocal.cpp Source/Sugar/SugarClean.cpp Source/Sugar/SugarMix.cpp Source/Sugar/SugarMaster.cpp Source/Sugar/SugarRefine.cpp Source/Sugar/SugarEvaluate.cpp ${LCS_CORE} Source/SoundReplace.cpp Source/Score.cpp Source/MidiImport.cpp Source/AudioFit.cpp Source/SoundInstrument.cpp Source/RecordedInstruments.cpp Source/AbletonImport.cpp Source/AudioEngine.cpp)
    target_include_directories(RenderTest PRIVATE Source)
    target_compile_definitions(RenderTest PRIVATE ${RENASOUND_DEFINITIONS})
    target_link_libraries(RenderTest PRIVATE RenasoundAssets ${RENASOUND_MODULES} juce::juce_recommended_config_flags)
endif()
