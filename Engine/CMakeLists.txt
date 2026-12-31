# Studio engine library (wraps Tracktion Engine). JUCE "shared code" pattern: the JUCE and Tracktion modules are
# compiled once into this static library; apps and plug-ins link it and inherit its include paths and definitions.
add_library(roomtone_engine STATIC Source/Studio.cpp Source/Studio.h Source/EqPlugin.cpp Source/EqPlugin.h Source/FxPlugin.cpp Source/FxPlugin.h Source/FxKinds.h Source/BlendaPlugin.cpp Source/BlendaPlugin.h Source/PadPlugin.cpp Source/PadPlugin.h Source/PadSettings.h Source/HostedPlugin.cpp Source/HostedPlugin.h Source/UserPlugins.cpp Source/UserPlugins.h Source/LiveSync.cpp Source/HostedParams.cpp Source/AudioAnalysis.cpp Source/LivePlayPlugin.cpp Source/LiveSync.h Source/MidiClock.cpp Source/MidiClock.h Source/NudgePlugin.cpp Source/NudgePlugin.h)
target_compile_features(roomtone_engine PUBLIC cxx_std_20)
target_include_directories(roomtone_engine PUBLIC Source)
target_compile_definitions(roomtone_engine PUBLIC
    $<IF:$<STREQUAL:${CMAKE_SYSTEM_NAME},iOS>,JUCE_PLUGINHOST_VST3=0,JUCE_PLUGINHOST_VST3=1> JUCE_PLUGINHOST_AU=1 JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0 JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_STRICT_REFCOUNTEDPOINTER=1 TRACKTION_ENABLE_TIMESTRETCH_SOUNDTOUCH=1 TRACKTION_ENABLE_TIMESTRETCH_SIGNALSMITH=1
    TRACKTION_LOG_DEVICES=0 JUCE_STANDALONE_APPLICATION=1)
target_link_libraries(roomtone_engine
    PRIVATE tracktion::tracktion_core tracktion::tracktion_engine tracktion::tracktion_graph
            juce::juce_audio_devices juce::juce_audio_processors juce::juce_audio_utils juce::juce_dsp juce::juce_cryptography
    PUBLIC roomtone_fx blenda_core lyricore_dsp juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
# ASIO (Windows audio interfaces): Steinberg's ASIO SDK, used under its GPLv3 licence. Point ROOMTONE_ASIO_SDK at the
# folder holding iasiodrv.h (and its siblings); without it Roomtone uses Windows Audio and DirectSound only.
set(ROOMTONE_ASIO_SDK "" CACHE STRING "ASIO SDK header folders (; separated)")
if (WIN32 AND ROOMTONE_ASIO_SDK)
    target_compile_definitions(roomtone_engine PUBLIC JUCE_ASIO=1)
    target_include_directories(roomtone_engine PUBLIC ${ROOMTONE_ASIO_SDK})
    message(STATUS "Roomtone: ASIO on (${ROOMTONE_ASIO_SDK})")
endif()
# Blenda's and Lyricore's full desktop editions (Hosted/), which also build on this library
target_link_libraries(roomtone_engine PUBLIC roomtone_blenda_full roomtone_lyricore_full roomtone_mastersession)
target_compile_definitions(roomtone_engine INTERFACE $<TARGET_PROPERTY:roomtone_engine,COMPILE_DEFINITIONS>)
target_include_directories(roomtone_engine INTERFACE $<TARGET_PROPERTY:roomtone_engine,INCLUDE_DIRECTORIES>)
set_target_properties(roomtone_engine PROPERTIES POSITION_INDEPENDENT_CODE TRUE VISIBILITY_INLINES_HIDDEN TRUE
                                                  C_VISIBILITY_PRESET hidden CXX_VISIBILITY_PRESET hidden)
if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(roomtone_engine PUBLIC atomic)
endif()

if (CMAKE_SYSTEM_NAME STREQUAL "iOS")
    return()   # the iPad build is just the app
endif()
add_executable(roomtone_engine_check ../Tests/EngineCheck.cpp)
target_compile_definitions(roomtone_engine_check PRIVATE ROOMTONE_BLENDA_PRESETS="${ROOMTONE_BLENDA_PRESETS}" ROOMTONE_LOOPS="${CMAKE_SOURCE_DIR}/Loops" ROOMTONE_INSTRUMENTS="${CMAKE_SOURCE_DIR}/Instruments")
target_link_libraries(roomtone_engine_check PRIVATE roomtone_engine)

# the community code against a local stand-in server (Community/tests/local_server.py)
add_executable(roomtone_community_check EXCLUDE_FROM_ALL ../Tests/CommunityCheck.cpp ../App/Source/Cloud.cpp ../App/Source/LiveSession.cpp)
target_link_libraries(roomtone_community_check PRIVATE roomtone_engine)

# makes the loop library (run by hand; the loops are kept in the repository)
add_executable(roomtone_make_loops EXCLUDE_FROM_ALL ../Tools/MakeLoops.cpp)
target_link_libraries(roomtone_make_loops PRIVATE roomtone_engine)

# recording through a simulated audio interface
add_executable(roomtone_record_check ../Tests/RecordCheck.cpp)
target_link_libraries(roomtone_record_check PRIVATE roomtone_engine)

# makes the manual's demo song (run by hand)
add_executable(roomtone_make_demo EXCLUDE_FROM_ALL ../Tools/MakeDemoSong.cpp)
target_compile_definitions(roomtone_make_demo PRIVATE ROOMTONE_LOOPS="${CMAKE_SOURCE_DIR}/Loops")
target_link_libraries(roomtone_make_demo PRIVATE roomtone_engine)
