cmake_minimum_required(VERSION 3.21)
project(GalStudioEditor VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)

set(CMAKE_PREFIX_PATH "F:/Qt/6.8.3/msvc2022_64" CACHE STRING "Qt prefix")

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Multimedia Network)

if (MSVC)
    add_compile_options(/utf-8 /MP)
endif ()

qt_standard_project_setup()

qt_add_executable(GalStudio WIN32
    src/main.cpp
    src/Model.h
    src/Model.cpp
    src/Theme.h
    src/Theme.cpp
    src/ProjectStore.h
    src/ProjectStore.cpp
    src/Canvas.h
    src/Canvas.cpp
    src/Panels.h
    src/Panels.cpp
    src/PropertiesPanel.h
    src/PropertiesPanel.cpp
    src/TimelinePanel.h
    src/TimelinePanel.cpp
    src/PreviewWindow.h
    src/PreviewWindow.cpp
    src/ImageTools.h
    src/ImageTools.cpp
    src/Tts.h
    src/Tts.cpp
    src/Dialogs.h
    src/Dialogs.cpp
    src/TransitionUtil.h
    src/TransitionUtil.cpp
    src/TransitionsPanel.h
    src/TransitionsPanel.cpp
    src/FlowPanel.h
    src/FlowPanel.cpp
    src/Icons.h
    src/Icons.cpp
    src/ToolsPanel.h
    src/ToolsPanel.cpp
    src/Exporter.h
    src/Exporter.cpp
    src/MainWindow.h
    src/MainWindow.cpp
    src/app.rc
)

set_target_properties(GalStudio PROPERTIES
    OUTPUT_NAME "GalStudio"
    WIN32_EXECUTABLE TRUE
)

target_link_libraries(GalStudio PRIVATE
    Qt6::Widgets
    Qt6::Multimedia
    Qt6::Network
    winmm
)

target_include_directories(GalStudio PRIVATE src)
