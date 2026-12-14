find_package(${QT_PACKAGE} REQUIRED COMPONENTS Test)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

add_executable(settings-test settings.cpp)
target_link_libraries(settings-test PRIVATE roadmap-ui-qt roadmap-core ${QT_PACKAGE}::Test)
add_test(NAME settings COMMAND settings-test)
add_executable(workbench-e2e workbench_e2e.cpp)
target_link_libraries(workbench-e2e PRIVATE roadmap-ui-qt roadmap-core ${QT_PACKAGE}::Test)
add_test(NAME workbench-e2e COMMAND workbench-e2e)
add_executable(graph-gestures graph_gestures.cpp)
target_link_libraries(graph-gestures PRIVATE roadmap-ui-qt roadmap-core ${QT_PACKAGE}::Test)
add_test(NAME graph-gestures COMMAND graph-gestures)
add_test(NAME runtime-logging
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/runtime_logging.py $<TARGET_FILE:roadmap-workbench>)

set_tests_properties(settings workbench-e2e graph-gestures PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
# The file-dialog and task-list workflows share one Qt application and run serially.
set_tests_properties(settings workbench-e2e PROPERTIES TIMEOUT 120)
set_tests_properties(graph-gestures PROPERTIES TIMEOUT 60)
set_tests_properties(runtime-logging PROPERTIES TIMEOUT 90)
if(WIN32)
    # Qt's offscreen platform uses FreeType instead of the Windows font database.
    set_property(TEST settings workbench-e2e graph-gestures runtime-logging APPEND PROPERTY
        ENVIRONMENT "QT_QPA_FONTDIR=$ENV{SystemRoot}/Fonts")
endif()

option(ROADMAP_DESKTOP_TESTS "Run the workbench test on an interactive Linux X11 desktop" OFF)
if(ROADMAP_DESKTOP_TESTS)
    add_test(NAME workbench-desktop
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/desktop_workspace.py $<TARGET_FILE:roadmap-workbench>)
    set_tests_properties(workbench-desktop PROPERTIES LABELS desktop RUN_SERIAL TRUE TIMEOUT 60)
endif()
