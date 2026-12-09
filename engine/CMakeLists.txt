cmake_minimum_required(VERSION 3.16)
project(moveout_engine VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

file(GLOB CORE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")
list(REMOVE_ITEM CORE_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp")
file(GLOB TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp")

add_library(moveout_core STATIC ${CORE_SOURCES})
target_include_directories(moveout_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_include_directories(moveout_core SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/third_party")

if(MSVC)
    target_compile_options(moveout_core PUBLIC /W4 /permissive- /utf-8 /EHsc)
else()
    target_compile_options(moveout_core PUBLIC -Wall -Wextra -Wpedantic)
endif()

add_executable(moveout_engine src/main.cpp)
target_link_libraries(moveout_engine PRIVATE moveout_core)

add_executable(moveout_tests ${TEST_SOURCES})
target_include_directories(moveout_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/tests")
target_link_libraries(moveout_tests PRIVATE moveout_core)

if(MINGW)
    # Static runtime: the .exe runs from Python's subprocess without MSYS2 DLLs on PATH.
    target_link_options(moveout_engine PRIVATE -static)
    target_link_options(moveout_tests PRIVATE -static)
endif()

enable_testing()
# Tests locate config/ and engine/tests/fixtures relative to the project root.
add_test(NAME unit COMMAND moveout_tests WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/..")
