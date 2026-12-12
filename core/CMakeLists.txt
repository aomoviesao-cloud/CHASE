cmake_minimum_required(VERSION 3.21)
project(dplc_core LANGUAGES CXX)

# The core is plain C++20 with no game headers. It builds on Linux CI for tests and
# is linked into the Windows F4SE plugin.

add_library(dplc_core STATIC
    src/road_graph.cpp
    src/threat.cpp
    src/sim.cpp
    src/placement.cpp
    src/config.cpp
    src/report.cpp
    src/battle.cpp
    src/war2.cpp
    src/war3.cpp
    src/war4.cpp
    src/knowledge.cpp
    src/waystations.cpp
    src/other_wars.cpp
    src/war5.cpp
    src/war6.cpp
    src/war7.cpp
    src/war8.cpp
    src/restore.cpp
    src/world.cpp
    src/camp.cpp
    src/camp_mind.cpp
    src/guard_hut.cpp
    src/post_search.cpp
)
target_compile_features(dplc_core PUBLIC cxx_std_20)
target_include_directories(dplc_core
    PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../third_party
)
if (MSVC)
    target_compile_options(dplc_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(dplc_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

option(DPLC_BUILD_TESTS "Build core unit tests" ON)
if (DPLC_BUILD_TESTS)
    enable_testing()
    add_executable(dplc_core_tests tests/tests.cpp tests/tests_post.cpp)
    target_link_libraries(dplc_core_tests PRIVATE dplc_core)
    add_test(NAME dplc_core_tests COMMAND dplc_core_tests)
endif()

option(DPLC_BUILD_TOOLS "Build the dplc_cli data validator" ON)
if (DPLC_BUILD_TOOLS)
    add_executable(dplc_cli tools/dplc_cli.cpp)
    target_link_libraries(dplc_cli PRIVATE dplc_core)
endif()
