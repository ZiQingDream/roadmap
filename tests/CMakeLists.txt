find_package(${QT_PACKAGE} REQUIRED COMPONENTS Test)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

add_executable(workbench-e2e workbench_e2e.cpp)
target_link_libraries(workbench-e2e PRIVATE roadmap-workbench-ui ${QT_PACKAGE}::Test)
add_test(NAME workbench-e2e COMMAND workbench-e2e)
add_test(NAME runtime-logging
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/runtime_logging.py $<TARGET_FILE:roadmap-workbench>)

set_tests_properties(workbench-e2e PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)
set_tests_properties(runtime-logging PROPERTIES TIMEOUT 90)
if(WIN32)
    # Qt's offscreen platform uses FreeType instead of the Windows font database.
    set_property(TEST workbench-e2e runtime-logging APPEND PROPERTY
        ENVIRONMENT "QT_QPA_FONTDIR=$ENV{SystemRoot}/Fonts")
endif()

add_subdirectory(project_logging)
