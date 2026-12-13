add_executable(session-test session.cpp)
target_link_libraries(session-test PRIVATE roadmap-core)
set_target_properties(session-test PROPERTIES AUTOMOC OFF AUTORCC OFF)
add_test(NAME session COMMAND session-test)

add_executable(workspace-test workspace.cpp)
target_link_libraries(workspace-test PRIVATE roadmap-core)
set_target_properties(workspace-test PROPERTIES AUTOMOC OFF AUTORCC OFF)
add_test(NAME workspace COMMAND workspace-test)

add_executable(command-test commands.cpp)
target_link_libraries(command-test PRIVATE roadmap-core)
set_target_properties(command-test PROPERTIES AUTOMOC OFF AUTORCC OFF)
add_test(NAME commands COMMAND command-test)

# Only this fault-injection test needs to corrupt an already loaded domain model.
add_executable(replay-failure-test replay_failure.cpp)
target_include_directories(replay-failure-test PRIVATE ../../src/application ../../src/infrastructure)
target_link_libraries(replay-failure-test PRIVATE roadmap-application roadmap-infrastructure roadmap-domain roadmap-workspace)
set_target_properties(replay-failure-test PROPERTIES AUTOMOC OFF AUTORCC OFF)
add_test(NAME replay-failure COMMAND replay-failure-test)
