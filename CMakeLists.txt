cmake_minimum_required(VERSION 3.16)
project(fractal_viewer LANGUAGES C CXX)

# Default to a Release build for single-config generators.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)

find_package(OpenGL REQUIRED)

# GLFW is the only external dependency. Use an installed copy if one is found
# (e.g. via vcpkg or a system package); otherwise download and build it.
find_package(glfw3 3.3 QUIET)
if(NOT glfw3_FOUND)
    message(STATUS "GLFW not found locally - fetching it with FetchContent")
    include(FetchContent)
    set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(
        glfw
        GIT_REPOSITORY https://github.com/glfw/glfw.git
        GIT_TAG        3.4
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(glfw)
endif()

# Vendored OpenGL loader.
add_library(glad STATIC third_party/glad/src/glad.c)
target_include_directories(glad PUBLIC third_party/glad/include)

add_executable(fractal_viewer src/main.cpp)
target_link_libraries(fractal_viewer PRIVATE glad glfw OpenGL::GL)

# Produce a self-contained binary on MinGW (no extra runtime DLLs needed).
if(MINGW)
    target_link_options(fractal_viewer PRIVATE
        -static -static-libgcc -static-libstdc++)
endif()
