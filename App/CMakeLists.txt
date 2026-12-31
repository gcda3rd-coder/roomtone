# Roomtone Studio app (desktop). JUCE and Tracktion are compiled once into roomtone_engine; the app only adds its UI.
set(ROOMTONE_APP_SOURCES Source/Main.cpp Source/StudioView.cpp Source/EqPanel.cpp Source/PianoRoll.cpp Source/KeysPanel.cpp Source/FxPanel.cpp Source/DrumGrid.cpp Source/LoopBrowser.cpp Source/SamplerPanel.cpp Source/SoundPanel.cpp Source/LooperPanel.cpp Source/PadsPanel.cpp Source/Theme.cpp Source/Cloud.cpp Source/CommunityView.cpp Source/LiveSession.cpp Source/VideoTools.cpp Source/Tour.cpp)
if (CMAKE_SYSTEM_NAME STREQUAL "iOS")
    # the iPad app: Roomtone's sounds and loops inside it; its songs in Files > On My iPad > Roomtone
    juce_add_gui_app(roomtone_app
        PRODUCT_NAME "Roomtune Studio Suite"
        BUNDLE_ID "org.roomtone.studio"
        VERSION ${PROJECT_VERSION}
        COMPANY_NAME "Roomtune"
        MICROPHONE_PERMISSION_ENABLED TRUE
        MICROPHONE_PERMISSION_TEXT "Roomtone records your voice and instruments."
        FILE_SHARING_ENABLED TRUE
        DOCUMENT_BROWSER_ENABLED TRUE
        BACKGROUND_AUDIO_ENABLED TRUE
        REQUIRES_FULL_SCREEN TRUE
        TARGETED_DEVICE_FAMILY "2"
        IPAD_SCREEN_ORIENTATIONS UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
        STATUS_BAR_HIDDEN TRUE
        ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/RoomtoneIcon-iOS.png"
        DOCUMENT_EXTENSIONS roomtone roomtonepack)
    target_sources(roomtone_app PRIVATE ${ROOMTONE_APP_SOURCES})
    set_target_properties(roomtone_app PROPERTIES XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED NO)
    # Sounds (Blenda presets) and Loops go inside the app (Main.cpp finds them next to the executable)
    add_custom_command(TARGET roomtone_app POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${ROOMTONE_BLENDA_PRESETS}" "$<TARGET_BUNDLE_DIR:roomtone_app>/Sounds"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/Loops" "$<TARGET_BUNDLE_DIR:roomtone_app>/Loops"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/Instruments" "$<TARGET_BUNDLE_DIR:roomtone_app>/Instruments")
else()
    # the logo: the .exe's icon (so the desktop and Start-menu shortcuts show it) and the Mac app's icon
    set(ROOMTONE_ICON_FILES)
    if (WIN32)
        set(ROOMTONE_ICON_FILES Resources/Roomtone.rc)
    elseif (APPLE)
        set(ROOMTONE_ICON_FILES Resources/Roomtone.icns)
        set_source_files_properties(Resources/Roomtone.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    endif()
    add_executable(roomtone_app WIN32 MACOSX_BUNDLE ${ROOMTONE_APP_SOURCES} ${ROOMTONE_ICON_FILES})
    if (APPLE)
        set_target_properties(roomtone_app PROPERTIES MACOSX_BUNDLE_ICON_FILE Roomtone.icns)
    endif()
endif()
# the interface font: Inter (SIL Open Font License, see Resources/Fonts/Inter-LICENSE.txt)
juce_add_binary_data(roomtone_fonts HEADER_NAME RoomtoneFonts.h NAMESPACE RoomtoneFonts
    SOURCES Resources/Fonts/Inter-Regular.ttf Resources/Fonts/Inter-SemiBold.ttf Resources/RoomtoneIcon-256.png)
target_link_libraries(roomtone_app PRIVATE roomtone_engine roomtone_fx roomtone_fonts)
if (WIN32)
    target_link_libraries(roomtone_app PRIVATE mfplat mf mfuuid ole32)   # Media Foundation: making videos smaller
endif()
# the community server this build talks to (set in CI from the repository's variables; can be changed in the app)
set(ROOMTONE_COMMUNITY_URL "" CACHE STRING "Roomtone Community server (Supabase project URL)")
set(ROOMTONE_COMMUNITY_KEY "" CACHE STRING "Roomtone Community public anon key")
# Roomtone's own community server (its publishable key is public by design: the database's row-level security rules
# decide what anyone may do). Another server can be set at build time or in the app (Community > Server settings).
if (ROOMTONE_COMMUNITY_URL STREQUAL "")
    set(ROOMTONE_COMMUNITY_URL "https://iewpxvqxlwnpxyiznyph.supabase.co")
    set(ROOMTONE_COMMUNITY_KEY "sb_publishable_awQEI2mdZqpLziFA2uYNTQ_wyfGm48O")
endif()
target_compile_definitions(roomtone_app PRIVATE ROOMTONE_COMMUNITY_URL="${ROOMTONE_COMMUNITY_URL}" ROOMTONE_COMMUNITY_KEY="${ROOMTONE_COMMUNITY_KEY}")
target_compile_definitions(roomtone_app PRIVATE ROOMTONE_VERSION="${PROJECT_VERSION}" ROOMTONE_BLENDA_PRESETS="${ROOMTONE_BLENDA_PRESETS}" ROOMTONE_LOOPS="${CMAKE_SOURCE_DIR}/Loops" ROOMTONE_INSTRUMENTS="${CMAKE_SOURCE_DIR}/Instruments" ROOMTONE_TRANSITIONS="${CMAKE_SOURCE_DIR}/Transitions")
set_target_properties(roomtone_app PROPERTIES
    OUTPUT_NAME "Roomtune Studio Suite"
    MACOSX_BUNDLE_BUNDLE_NAME "Roomtune Studio Suite"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.roomtone.studio"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")
