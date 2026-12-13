cmake_minimum_required(VERSION 3.16)

# Also usable as an independent build, with the roadmap sources alongside this example.
if(NOT TARGET roadmap-core)
    project(roadmap-example LANGUAGES CXX)
    set(ROADMAP_BUILD_GUI OFF CACHE BOOL "Build the workbench" FORCE)
    set(BUILD_TESTING OFF CACHE BOOL "Build tests" FORCE)
    add_subdirectory(../.. roadmap EXCLUDE_FROM_ALL)
endif()

add_executable(roadmap-example main.cpp)
target_link_libraries(roadmap-example PRIVATE roadmap-core)
set_target_properties(roadmap-example PROPERTIES AUTOMOC OFF AUTORCC OFF)
if(MSVC)
    target_compile_options(roadmap-example PRIVATE /utf-8)
endif()
