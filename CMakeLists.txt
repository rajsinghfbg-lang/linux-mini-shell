cmake_minimum_required(VERSION 3.16)
project(linux_mini_shell VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(mini_shell_core STATIC
    src/Builtins.cpp
    src/Executor.cpp
    src/JobManager.cpp
    src/LineEditor.cpp
    src/Parser.cpp
    src/ProcessManager.cpp
    src/Shell.cpp
    src/SignalHandler.cpp
)

target_include_directories(mini_shell_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_options(mini_shell_core PRIVATE -Wall -Wextra -Wpedantic -g)

add_executable(mini_shell src/main.cpp)
target_link_libraries(mini_shell PRIVATE mini_shell_core)
target_compile_options(mini_shell PRIVATE -Wall -Wextra -Wpedantic -g)

enable_testing()

add_executable(parser_tests tests/parser_tests.cpp)
target_link_libraries(parser_tests PRIVATE mini_shell_core)
target_compile_options(parser_tests PRIVATE -Wall -Wextra -Wpedantic -g)
add_test(NAME ParserTests COMMAND parser_tests)

add_executable(execution_tests tests/execution_tests.cpp)
target_link_libraries(execution_tests PRIVATE mini_shell_core)
target_compile_options(execution_tests PRIVATE -Wall -Wextra -Wpedantic -g)
add_test(NAME ExecutionTests COMMAND execution_tests)

add_executable(process_tests tests/process_tests.cpp)
target_link_libraries(process_tests PRIVATE mini_shell_core)
target_compile_options(process_tests PRIVATE -Wall -Wextra -Wpedantic -g)
add_test(NAME ProcessTests COMMAND process_tests)
