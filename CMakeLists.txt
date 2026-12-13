cmake_minimum_required(VERSION 3.16)
project(roadmap-workbench VERSION 0.1.0 LANGUAGES CXX)

include(CTest)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_subdirectory(include)
if(BUILD_TESTING)
    add_subdirectory(tests/api)
endif()

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

# Target Qt 6.8 Widgets and keep the Qt 5.14 desktop kit usable.
find_package(Qt6 QUIET COMPONENTS Widgets OpenGL)
if (Qt6_FOUND)
    set(QT_PACKAGE Qt6)
else()
    find_package(Qt5 5.14 REQUIRED COMPONENTS Widgets OpenGL)
    set(QT_PACKAGE Qt5)
endif()

option(ROADMAP_FETCH_YAML_CPP "Build a pinned yaml-cpp from source" OFF)
if(ROADMAP_FETCH_YAML_CPP)
    include(FetchContent)
    function(add_roadmap_yaml_cpp)
        # yaml-cpp 0.8 declares CMake 3.4, which CMake 4 no longer accepts.
        set(CMAKE_POLICY_VERSION_MINIMUM 3.16)
        set(CMAKE_AUTOMOC OFF)
        set(CMAKE_AUTORCC OFF)
        set(YAML_CPP_BUILD_TOOLS OFF)
        set(YAML_BUILD_SHARED_LIBS OFF)
        if(POLICY CMP0135)
            cmake_policy(SET CMP0135 NEW)
        endif()
        FetchContent_Declare(yaml-cpp
            URL https://codeload.github.com/jbeder/yaml-cpp/tar.gz/refs/tags/0.8.0
            URL_HASH SHA256=fbe74bbdcee21d656715688706da3c8becfd946d92cd44705cc6098bb23b3a16)
        FetchContent_MakeAvailable(yaml-cpp)
    endfunction()
    add_roadmap_yaml_cpp()
else()
    find_package(yaml-cpp CONFIG REQUIRED)
endif()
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

if(MSVC)
    add_compile_options(/utf-8)
    set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT roadmap-workbench)
endif()

if(WIN32 AND NOT DEFINED CMAKE_RUNTIME_OUTPUT_DIRECTORY)
    # All executables share the deployed Qt DLLs and platform plugins.
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
endif()

set(UI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src/ui)

add_library(roadmap-domain STATIC src/domain/project.hpp src/domain/project.cpp)
target_link_libraries(roadmap-domain PUBLIC roadmap-api ${QT_PACKAGE}::Core)
target_include_directories(roadmap-domain PUBLIC src/domain)

add_library(roadmap-workbench-ui OBJECT
    src/appconfig.hpp
    src/appconfig.cpp
    src/logging.hpp
    src/logging.cpp
    ${UI_DIR}/assets/paper.qrc
    ${UI_DIR}/theme.hpp
    ${UI_DIR}/theme.cpp
    src/infrastructure/historycodec.cpp
    ${UI_DIR}/historytext.cpp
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
    ${UI_DIR}/taskpicker.hpp
    ${UI_DIR}/taskpicker.cpp
    ${UI_DIR}/mainwindow.hpp
    ${UI_DIR}/mainwindow.cpp
)

target_link_libraries(roadmap-workbench-ui PUBLIC roadmap-domain ${QT_PACKAGE}::Widgets QtNodes::QtNodes PRIVATE ${YAML_CPP_TARGET})
target_include_directories(roadmap-workbench-ui PUBLIC src ${UI_DIR} PRIVATE src/infrastructure)

add_executable(roadmap-workbench src/main.cpp)
target_link_libraries(roadmap-workbench PRIVATE roadmap-workbench-ui)
target_compile_definitions(roadmap-workbench PRIVATE ROADMAP_VERSION="${PROJECT_VERSION}")

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

option(ROADMAP_BUILD_BENCHMARKS "Build the optional workbench performance probe" OFF)
if(ROADMAP_BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()
