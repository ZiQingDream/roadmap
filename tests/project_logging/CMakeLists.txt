cmake_minimum_required(VERSION 3.16)

if(TARGET roadmap-domain)
    add_executable(project-logging-test project_logging.cpp)
    target_link_libraries(project-logging-test PRIVATE roadmap-domain roadmap-infrastructure ${QT_PACKAGE}::Test)
    target_include_directories(project-logging-test PRIVATE ../../src/infrastructure ../../src/application)
    add_test(NAME project-logging COMMAND project-logging-test)
    set_tests_properties(project-logging PROPERTIES TIMEOUT 30)
    return()
endif()

project(roadmap-project-logging-test LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Test)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Test)

set(SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../src")
set(WORKSPACE "${SOURCE_DIR}/workspace")
set(INFRA "${SOURCE_DIR}/infrastructure")
add_executable(project-logging-test project_logging.cpp "${WORKSPACE}/browsing.cpp" "${WORKSPACE}/commands.cpp"
               "${WORKSPACE}/layout.cpp" "${SOURCE_DIR}/domain/project.cpp"
               "${INFRA}/canvasfile.cpp" "${INFRA}/historycodec.cpp" "${INFRA}/logging.cpp")
target_include_directories(project-logging-test PRIVATE "${WORKSPACE}" "${INFRA}" "${SOURCE_DIR}/application" "${SOURCE_DIR}/domain" "${SOURCE_DIR}/../include")
target_link_libraries(project-logging-test PRIVATE Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::Test)

enable_testing()
add_test(NAME project-logging COMMAND project-logging-test)
