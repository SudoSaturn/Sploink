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

add_compile_options(-Wall -Wextra -Wpedantic)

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

if(APPLE)
    set_target_properties(sploink PROPERTIES
        MACOSX_BUNDLE_BUNDLE_NAME "Sploink"
        MACOSX_BUNDLE_GUI_IDENTIFIER "app.sploink"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    )
endif()

install(TARGETS sploink
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION bin
)
