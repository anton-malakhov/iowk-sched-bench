cmake_minimum_required(VERSION 3.20)
project(iowq-bench VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(IOWQ_BENCH_SANITIZE "off" CACHE STRING "Sanitizer: off, address, undefined, thread")
set_property(CACHE IOWQ_BENCH_SANITIZE PROPERTY STRINGS off address undefined thread)

find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBURING REQUIRED IMPORTED_TARGET liburing)
find_package(Threads REQUIRED)

execute_process(
  COMMAND git rev-parse --short=12 HEAD
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
  OUTPUT_VARIABLE IOWQ_BENCH_GIT_COMMIT
  OUTPUT_STRIP_TRAILING_WHITESPACE
  ERROR_QUIET
  RESULT_VARIABLE GIT_RESULT)
if(NOT GIT_RESULT EQUAL 0 OR IOWQ_BENCH_GIT_COMMIT STREQUAL "")
  set(IOWQ_BENCH_GIT_COMMIT "unknown")
else()
  execute_process(
    COMMAND git status --porcelain --untracked-files=no
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    OUTPUT_VARIABLE GIT_DIRTY
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET)
  if(NOT GIT_DIRTY STREQUAL "")
    string(APPEND IOWQ_BENCH_GIT_COMMIT "-dirty")
  endif()
endif()

add_library(iowqbench_core STATIC
  src/affinity.cpp
  src/cached_read.cpp
  src/competitor.cpp
  src/engine.cpp
  src/iowq.cpp
  src/multi_ring.cpp
  src/options.cpp
  src/result.cpp
  src/system_info.cpp
  src/topology.cpp
  src/worker_monitor.cpp
  src/write_workload.cpp
)
target_include_directories(iowqbench_core PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_compile_definitions(iowqbench_core PUBLIC
  IOWQ_BENCH_GIT_COMMIT="${IOWQ_BENCH_GIT_COMMIT}")
target_compile_options(iowqbench_core PRIVATE
  -Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor -Wold-style-cast
  -Woverloaded-virtual -Wpointer-arith -Wcast-qual -Wformat=2)
target_link_libraries(iowqbench_core PUBLIC PkgConfig::LIBURING Threads::Threads)

if(NOT IOWQ_BENCH_SANITIZE STREQUAL "off")
  target_compile_options(iowqbench_core PUBLIC -fsanitize=${IOWQ_BENCH_SANITIZE} -fno-omit-frame-pointer -g)
  target_link_options(iowqbench_core PUBLIC -fsanitize=${IOWQ_BENCH_SANITIZE})
  message(STATUS "Sanitizers enabled: ${IOWQ_BENCH_SANITIZE}")
endif()

add_executable(iowq-bench src/main.cpp)
target_link_libraries(iowq-bench PRIVATE iowqbench_core)

enable_testing()

add_executable(iowq_unit_tests tests/test_main.cpp)
target_link_libraries(iowq_unit_tests PRIVATE iowqbench_core)
add_test(NAME unit COMMAND iowq_unit_tests)

find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
  add_test(NAME cli_tests
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_cli.py $<TARGET_FILE:iowq-bench>)
  set_tests_properties(cli_tests PROPERTIES TIMEOUT 120)
  add_test(NAME analysis_tests
    COMMAND ${Python3_EXECUTABLE} -m unittest discover -s ${CMAKE_SOURCE_DIR}/tests -p "test_analysis.py")
  set_tests_properties(analysis_tests PROPERTIES
    ENVIRONMENT "PYTHONPATH=${CMAKE_SOURCE_DIR}/scripts")
endif()

install(TARGETS iowq-bench RUNTIME DESTINATION bin)
