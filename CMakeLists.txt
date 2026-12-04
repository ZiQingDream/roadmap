cmake_minimum_required(VERSION 3.16)
project(roadmap-workbench VERSION 0.1.0 LANGUAGES CXX)

include(CTest)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

# Product target is Qt 6.8 Widgets. This machine may only have Qt 5.15 or 6.2;
# the source stays on the shared Widgets API and prefers Qt 6 when it exists.
find_package(Qt6 QUIET COMPONENTS Widgets OpenGL)
if (Qt6_FOUND)
    set(QT_PACKAGE Qt6)
else()
    find_package(Qt5 5.15 REQUIRED COMPONENTS Widgets OpenGL)
    set(QT_PACKAGE Qt5)
endif()

find_package(yaml-cpp CONFIG REQUIRED)
if (TARGET yaml-cpp::yaml-cpp)
    set(YAML_CPP_TARGET yaml-cpp::yaml-cpp)
else()
    set(YAML_CPP_TARGET yaml-cpp)
endif()

function(add_roadmap_qtnodes)
    if (QT_PACKAGE STREQUAL "Qt6")
        set(USE_QT6 ON)
    else()
        set(USE_QT6 OFF)
    endif()
    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_TESTING OFF)
    set(BUILD_EXAMPLES OFF)
    set(BUILD_DOCS OFF)
    # QtNodes 3.2.2 (d76d1ba072b06ff6170a0764fea64739dabe0df8)
    add_subdirectory(src/deps/qtnodes EXCLUDE_FROM_ALL)
endfunction()

add_roadmap_qtnodes()

set(UI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src/ui)

add_library(roadmap-workbench-ui OBJECT
    src/appconfig.hpp
    src/appconfig.cpp
    src/logging.hpp
    src/logging.cpp
    ${UI_DIR}/assets/paper.qrc
    ${UI_DIR}/theme.hpp
    ${UI_DIR}/theme.cpp
    ${UI_DIR}/project.hpp
    ${UI_DIR}/project.cpp
    ${UI_DIR}/canvasfile.hpp
    ${UI_DIR}/canvasfile.cpp
    ${UI_DIR}/graphmodel.hpp
    ${UI_DIR}/graphmodel.cpp
    ${UI_DIR}/graphview.hpp
    ${UI_DIR}/graphview.cpp
    ${UI_DIR}/panels.hpp
    ${UI_DIR}/panels.cpp
    ${UI_DIR}/dialogs.hpp
    ${UI_DIR}/dialogs.cpp
    ${UI_DIR}/mainwindow.hpp
    ${UI_DIR}/mainwindow.cpp
)

target_link_libraries(roadmap-workbench-ui PUBLIC ${QT_PACKAGE}::Widgets QtNodes::QtNodes PRIVATE ${YAML_CPP_TARGET})
target_include_directories(roadmap-workbench-ui PUBLIC src ${UI_DIR})

add_executable(roadmap-workbench src/main.cpp)
target_link_libraries(roadmap-workbench PRIVATE roadmap-workbench-ui)
target_compile_definitions(roadmap-workbench PRIVATE ROADMAP_VERSION="${PROJECT_VERSION}")

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
