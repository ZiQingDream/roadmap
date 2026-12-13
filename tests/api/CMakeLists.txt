cmake_minimum_required(VERSION 3.16)

if(NOT TARGET roadmap-api)
    project(roadmap-api-consumer LANGUAGES CXX)
    add_subdirectory(../../include roadmap-api)
endif()

add_library(roadmap-api-consumer OBJECT consumer.cpp)
target_link_libraries(roadmap-api-consumer PRIVATE roadmap-api)
set_target_properties(roadmap-api-consumer PROPERTIES AUTOMOC OFF AUTORCC OFF)
