cmake_minimum_required(VERSION 3.16)
project(roadmap-workbench VERSION 0.2.0 LANGUAGES CXX)

include(CTest)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_subdirectory(include)
if(BUILD_TESTING)
    add_subdirectory(tests/api)
endif()

option(ROADMAP_BUILD_GUI "Build the Qt desktop workbench" ON)
set(ROADMAP_QT_COMPONENTS Core)
if(ROADMAP_BUILD_GUI)
    list(APPEND ROADMAP_QT_COMPONENTS Widgets OpenGL)
endif()
find_package(Qt6 QUIET COMPONENTS ${ROADMAP_QT_COMPONENTS})
if (Qt6_FOUND)
    set(QT_PACKAGE Qt6)
else()
    find_package(Qt5 5.14 REQUIRED COMPONENTS ${ROADMAP_QT_COMPONENTS})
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

if(ROADMAP_BUILD_GUI)
    add_roadmap_qtnodes()
endif()

if(MSVC)
    add_compile_options(/utf-8)
    if(ROADMAP_BUILD_GUI)
        set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT roadmap-workbench)
    endif()
endif()

if(WIN32 AND NOT DEFINED CMAKE_RUNTIME_OUTPUT_DIRECTORY)
    # All executables share the deployed Qt DLLs and platform plugins.
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
endif()

add_library(roadmap-workspace STATIC
    src/workspace/browsing.cpp
    src/workspace/commands.cpp
    src/workspace/layout.cpp
)
target_include_directories(roadmap-workspace PUBLIC src/workspace)
target_link_libraries(roadmap-workspace PUBLIC ${QT_PACKAGE}::Core roadmap-api)

add_library(roadmap-domain STATIC src/domain/project.hpp src/domain/project.cpp)
target_link_libraries(roadmap-domain PUBLIC ${QT_PACKAGE}::Core roadmap-api)
target_include_directories(roadmap-domain PUBLIC src/domain)

add_library(roadmap-application STATIC
    src/application/session.cpp
    src/application/queries.cpp
    src/application/commands.cpp
    src/application/workspace.cpp
)
target_link_libraries(roadmap-application PRIVATE roadmap-domain roadmap-workspace)
target_include_directories(roadmap-application PRIVATE src/application)

add_library(roadmap-infrastructure STATIC
    src/infrastructure/appconfig.cpp
    src/infrastructure/logging.cpp
    src/infrastructure/canvasfile.cpp
    src/infrastructure/historycodec.cpp
    src/infrastructure/repositories.cpp
)
target_link_libraries(roadmap-infrastructure PRIVATE roadmap-domain roadmap-workspace ${YAML_CPP_TARGET})
target_include_directories(roadmap-infrastructure PRIVATE src/application)

add_library(roadmap-core STATIC src/core.cpp)
target_include_directories(roadmap-core PRIVATE src/application)
target_link_libraries(roadmap-core PUBLIC roadmap-api PRIVATE roadmap-application roadmap-infrastructure roadmap-domain roadmap-workspace)

if(BUILD_TESTING)
    add_subdirectory(tests/core)
    add_subdirectory(tests/project_logging)
    add_subdirectory(examples/consumer)
    add_test(NAME consumer COMMAND roadmap-example)
endif()

if(NOT ROADMAP_BUILD_GUI)
    return()
endif()

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(UI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src/ui/qt)
add_library(roadmap-ui-qt OBJECT
    ${UI_DIR}/settingsdialog.cpp
    ${UI_DIR}/shortcuteditor.cpp
    ${UI_DIR}/preferences.cpp
    ${UI_DIR}/shortcuts.cpp
    ${UI_DIR}/presenter.hpp
    ${UI_DIR}/presenter.cpp
    ${UI_DIR}/actions.cpp
    ${UI_DIR}/read_model.cpp
    ${UI_DIR}/qt_values.hpp
    ${UI_DIR}/status.hpp
    ${UI_DIR}/assets/paper.qrc
    ${UI_DIR}/theme.hpp
    ${UI_DIR}/theme.cpp
    ${UI_DIR}/graphmodel.hpp
    ${UI_DIR}/graphmodel.cpp
    ${UI_DIR}/graphview.hpp
    ${UI_DIR}/graphview.cpp
    ${UI_DIR}/panels.hpp
    ${UI_DIR}/panels.cpp
    ${UI_DIR}/historytext.cpp
    ${UI_DIR}/dialogs.hpp
    ${UI_DIR}/dialogs.cpp
    ${UI_DIR}/taskpicker.hpp
    ${UI_DIR}/taskpicker.cpp
    ${UI_DIR}/mainwindow.hpp
    ${UI_DIR}/mainwindow.cpp
)

target_link_libraries(roadmap-ui-qt PUBLIC roadmap-api ${QT_PACKAGE}::Widgets QtNodes::QtNodes)
target_include_directories(roadmap-ui-qt PUBLIC ${UI_DIR})

add_executable(roadmap-workbench src/main.cpp)
target_link_libraries(roadmap-workbench PRIVATE roadmap-ui-qt roadmap-core)
target_include_directories(roadmap-workbench PRIVATE src/infrastructure)
target_compile_definitions(roadmap-workbench PRIVATE ROADMAP_VERSION="${PROJECT_VERSION}")

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

option(ROADMAP_BUILD_BENCHMARKS "Build the optional workbench performance probe" OFF)
if(ROADMAP_BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()
