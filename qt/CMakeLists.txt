cmake_minimum_required(VERSION 3.16)
project(roadmap-workbench VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# Product target is Qt 6.8 Widgets. This machine may only have Qt 5.15;
# the source stays on the shared Widgets API and prefers Qt 6 when it exists.
find_package(Qt6 QUIET COMPONENTS Widgets)
if (Qt6_FOUND)
    set(QT_PACKAGE Qt6)
else()
    find_package(Qt5 REQUIRED COMPONENTS Widgets)
    set(QT_PACKAGE Qt5)
endif()

add_executable(roadmap-workbench
    src/main.cpp
    src/theme.hpp
    src/theme.cpp
    src/project.hpp
    src/project.cpp
    src/graphview.hpp
    src/graphview.cpp
    src/panels.hpp
    src/panels.cpp
    src/dialogs.hpp
    src/dialogs.cpp
    src/mainwindow.hpp
    src/mainwindow.cpp
)

target_link_libraries(roadmap-workbench PRIVATE ${QT_PACKAGE}::Widgets)
target_include_directories(roadmap-workbench PRIVATE src)
