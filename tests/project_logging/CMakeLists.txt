cmake_minimum_required(VERSION 3.16)

if(TARGET roadmap-workbench-ui)
    add_executable(project-logging-test project_logging.cpp)
    target_link_libraries(project-logging-test PRIVATE roadmap-workbench-ui ${QT_PACKAGE}::Test)
    add_test(NAME project-logging COMMAND project-logging-test)
    set_tests_properties(project-logging PROPERTIES TIMEOUT 30)
    return()
endif()

project(roadmap-project-logging-test LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets Test)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets Test)

set(SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../src")
set(UI_DIR "${SOURCE_DIR}/ui")
add_executable(project-logging-test project_logging.cpp "${SOURCE_DIR}/domain/project.cpp"
               "${SOURCE_DIR}/infrastructure/historycodec.cpp" "${UI_DIR}/canvasfile.cpp" "${SOURCE_DIR}/logging.cpp")
target_include_directories(project-logging-test PRIVATE "${SOURCE_DIR}/../include" "${SOURCE_DIR}/infrastructure" "${UI_DIR}" "${SOURCE_DIR}" "${SOURCE_DIR}/domain" "${SOURCE_DIR}/deps/qtnodes/include")
target_compile_definitions(project-logging-test PRIVATE NODE_EDITOR_STATIC)
target_link_libraries(project-logging-test PRIVATE Qt${QT_VERSION_MAJOR}::Widgets Qt${QT_VERSION_MAJOR}::Test)

enable_testing()
add_test(NAME project-logging COMMAND project-logging-test)
