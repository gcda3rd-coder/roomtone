# Blenda's and Lyricore's own desktop editions (their full screens and engines), built into Roomtone so a track can
# use them directly: no plug-in files, nothing to install. Same author, AGPLv3.
file(GLOB_RECURSE RT_BLENDA_PRESET_FILES CONFIGURE_DEPENDS ${ROOMTONE_BLENDA_DIR}/Presets/*.json)
file(GLOB RT_BLENDA_ART_FILES CONFIGURE_DEPENDS ${ROOMTONE_BLENDA_DIR}/Assets/instruments/ui/*.png)
juce_add_binary_data(roomtone_blenda_data NAMESPACE BlendaData SOURCES ${RT_BLENDA_PRESET_FILES} ${RT_BLENDA_ART_FILES})

set(BD ${ROOMTONE_BLENDA_DIR}/Desktop/Source)
add_library(roomtone_blenda_full STATIC
    ${BD}/BlendaParameter.cpp ${BD}/PresetLibrary.cpp ${BD}/PluginProcessor.cpp ${BD}/PluginHost.cpp ${BD}/PluginEditor.cpp
    ${BD}/ui/Controls.cpp ${BD}/ui/Panels.cpp ${BD}/ui/Pages.cpp ${BD}/ui/HostUi.cpp MakeBlenda.cpp)
target_include_directories(roomtone_blenda_full PRIVATE ${BD})
# its plug-in entry point is renamed: Roomtone creates it directly
set_source_files_properties(${BD}/PluginProcessor.cpp PROPERTIES COMPILE_DEFINITIONS "createPluginFilter=roomtoneUnusedBlendaEntry")
target_link_libraries(roomtone_blenda_full PRIVATE roomtone_engine blenda_core roomtone_blenda_data)

set(LD ${ROOMTONE_LYRICORE_DIR}/Desktop/Source)
add_library(roomtone_lyricore_full STATIC
    ${LD}/LyricoreParameter.cpp ${LD}/PluginProcessor.cpp ${LD}/PluginEditor.cpp ${LD}/ui/Controls.cpp ${LD}/ui/MorphWheel.cpp
    ${LD}/ui/Meters.cpp ${LD}/ui/Visuals.cpp MakeLyricore.cpp)
target_include_directories(roomtone_lyricore_full PRIVATE ${LD})
set_source_files_properties(${LD}/PluginProcessor.cpp PROPERTIES COMPILE_DEFINITIONS "createPluginFilter=roomtoneUnusedLyricoreEntry")
target_link_libraries(roomtone_lyricore_full PRIVATE roomtone_engine lyricore_dsp)

# Master Session (GC Master Session, MIT): the mastering suite's own engine and six-page screen
add_library(roomtone_mastersession STATIC MasterSession/MakeMasterSession.cpp)
target_include_directories(roomtone_mastersession PRIVATE MasterSession MasterSession/src)
target_link_libraries(roomtone_mastersession PRIVATE roomtone_engine)
if (MSVC)
    target_compile_options(roomtone_mastersession PRIVATE /bigobj /wd4244 /wd4267 /wd4305 /wd4996 /wd4100 /wd4456 /wd4458 /wd4189)
else()
    target_compile_options(roomtone_mastersession PRIVATE -w)
endif()
