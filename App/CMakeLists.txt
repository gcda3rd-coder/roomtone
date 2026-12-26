# Roomtone Studio app (desktop). JUCE and Tracktion are compiled once into roomtone_engine; the app only adds its UI.
add_executable(roomtone_app WIN32 MACOSX_BUNDLE Source/Main.cpp Source/StudioView.cpp Source/EqPanel.cpp Source/PianoRoll.cpp Source/KeysPanel.cpp Source/FxPanel.cpp Source/DrumGrid.cpp Source/LoopBrowser.cpp Source/SamplerPanel.cpp Source/LooperPanel.cpp Source/PadsPanel.cpp Source/Theme.cpp)
# the interface font: Inter (SIL Open Font License, see Resources/Fonts/Inter-LICENSE.txt)
juce_add_binary_data(roomtone_fonts HEADER_NAME RoomtoneFonts.h NAMESPACE RoomtoneFonts
    SOURCES Resources/Fonts/Inter-Regular.ttf Resources/Fonts/Inter-SemiBold.ttf)
target_link_libraries(roomtone_app PRIVATE roomtone_engine roomtone_fx roomtone_fonts)
target_compile_definitions(roomtone_app PRIVATE ROOMTONE_VERSION="${PROJECT_VERSION}" ROOMTONE_BLENDA_PRESETS="${ROOMTONE_BLENDA_PRESETS}" ROOMTONE_LOOPS="${CMAKE_SOURCE_DIR}/Loops")
set_target_properties(roomtone_app PROPERTIES
    OUTPUT_NAME "Roomtone"
    MACOSX_BUNDLE_BUNDLE_NAME "Roomtone"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.roomtone.studio"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")
