add_executable(session-test session.cpp)
target_link_libraries(session-test PRIVATE roadmap-core)
set_target_properties(session-test PROPERTIES AUTOMOC OFF AUTORCC OFF)
add_test(NAME session COMMAND session-test)

add_executable(command-test commands.cpp)
target_link_libraries(command-test PRIVATE roadmap-core)
set_target_properties(command-test PROPERTIES AUTOMOC OFF AUTORCC OFF)
add_test(NAME commands COMMAND command-test)
