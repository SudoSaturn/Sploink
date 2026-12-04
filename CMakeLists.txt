cmake_minimum_required(VERSION 3.20)
project(Sploink VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

if(MSVC)
    add_compile_options(/W4 /permissive-)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Widgets Network Concurrent WebEngineWidgets)

qt_standard_project_setup()

set(SPLOINK_SOURCES
    src/main.cpp
    src/AppPaths.cpp
    src/Clip.cpp
    src/Theme.cpp
    src/CaptionParser.cpp
    src/PlayphraseClient.cpp
    src/YarnClient.cpp
    src/SearchEngine.cpp
    src/AudioEngine.cpp
    src/WaveformWidget.cpp
    src/ResultListWidget.cpp
    src/MainWindow.cpp
)

set(SPLOINK_HEADERS
    src/AppPaths.h
    src/Clip.h
    src/Theme.h
    src/CaptionParser.h
    src/PlayphraseClient.h
    src/YarnClient.h
    src/SearchEngine.h
    src/AudioEngine.h
    src/WaveformWidget.h
    src/ResultListWidget.h
    src/MainWindow.h
)

qt_add_executable(sploink WIN32 MACOSX_BUNDLE
    ${SPLOINK_SOURCES}
    ${SPLOINK_HEADERS}
    resources/app.qrc
)

target_link_libraries(sploink PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
    Qt6::Concurrent
    Qt6::WebEngineWidgets
)

target_sources(sploink PRIVATE
    src/YarnChallengeDialog.cpp
    src/YarnChallengeDialog.h
)

if(WIN32)
    target_sources(sploink PRIVATE resources/sploink.rc)
endif()

if(UNIX AND NOT APPLE)
    foreach(size 16 32 48 64 128 256 512)
        install(FILES "resources/icons/${size}x${size}/sploink.png"
            DESTINATION "share/icons/hicolor/${size}x${size}/apps")
    endforeach()
    install(FILES resources/sploink.desktop
        DESTINATION share/applications)
endif()

if(APPLE)
    set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/resources/Icon.icns" PROPERTIES
        MACOSX_PACKAGE_LOCATION "Resources"
    )
    target_sources(sploink PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/resources/Icon.icns")

    set_target_properties(sploink PROPERTIES
        MACOSX_BUNDLE_BUNDLE_NAME "Sploink"
        MACOSX_BUNDLE_GUI_IDENTIFIER "app.sploink"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_ICON_FILE "Icon.icns"
    )
endif()

install(TARGETS sploink
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION bin
)