cmake_minimum_required(VERSION 3.21)

# F4SE plugin build (Windows / MSVC only).
# Uses CommonLibF4 from vcpkg; see plugin/README.md for setup.

project(DPLC VERSION 0.1.0 LANGUAGES CXX)

if (NOT MSVC)
    message(FATAL_ERROR "The F4SE plugin must be built with MSVC on Windows. "
                        "Use core/ alone to build and run the unit tests elsewhere.")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(DPLC_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../core ${CMAKE_BINARY_DIR}/core)

find_package(CommonLibF4 CONFIG REQUIRED)

add_library(DPLC SHARED
    src/main.cpp
    src/papyrus.cpp
    src/runtime.cpp
)
target_link_libraries(DPLC PRIVATE dplc_core CommonLibF4::CommonLibF4)
target_compile_options(DPLC PRIVATE /W4 /permissive- /Zc:preprocessor /utf-8)
target_compile_definitions(DPLC PRIVATE _UNICODE UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)

# Optional: copy the DLL straight into your mod folder after each build, e.g.
#   cmake -DDPLC_DEPLOY_DIR="D:/MO2/mods/DPLC/F4SE/Plugins" ..
set(DPLC_DEPLOY_DIR "" CACHE PATH "Folder to copy DPLC.dll into after building")
if (DPLC_DEPLOY_DIR)
    add_custom_command(TARGET DPLC POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:DPLC> "${DPLC_DEPLOY_DIR}")
endif()
