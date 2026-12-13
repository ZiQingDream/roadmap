add_library(roadmap-api INTERFACE)
target_compile_features(roadmap-api INTERFACE cxx_std_17)
target_include_directories(roadmap-api INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}")
