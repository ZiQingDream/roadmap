cmake_minimum_required(VERSION 3.16)
project(roadmap-project-logging-test LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets Test)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets Test)

set(UI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../src/ui")
add_executable(project-logging-test project_logging.cpp "${UI_DIR}/project.cpp" "${UI_DIR}/theme.cpp")
target_include_directories(project-logging-test PRIVATE "${UI_DIR}")
target_link_libraries(project-logging-test PRIVATE Qt${QT_VERSION_MAJOR}::Widgets Qt${QT_VERSION_MAJOR}::Test)

enable_testing()
add_test(NAME project-logging COMMAND project-logging-test)
