# CDP-Tests: portable build of the core tests (no CSPICE needed).
#
# Used by the GitHub Actions workflow on Windows, Linux and macOS.
# Locally:
#   cmake -S tests -B build-tests
#   cmake --build build-tests --config Release
#   ctest --test-dir build-tests -C Release --output-on-failure

cmake_minimum_required(VERSION 3.20)
project(cdp_tests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(cdp_tests
    test_main.cpp
    ../cdp_core.cpp
    ../detector/cdp_detector.cpp
)

if(MSVC)
    target_compile_options(cdp_tests PRIVATE /W4 /utf-8)
else()
    target_compile_options(cdp_tests PRIVATE -Wall -Wextra)
endif()

enable_testing()
add_test(NAME cdp_tests COMMAND cdp_tests)
