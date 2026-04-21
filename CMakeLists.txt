cmake_minimum_required(VERSION 3.16)
project(ftxone VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ── ftxone library ─────────────────────────────────────────────────────────────
# Single-file distribution of FTXUI.  Consumers need only:
#   target_link_libraries(my_target PRIVATE ftxone)
#   #include "ftxui.hpp"
add_library(ftxone STATIC ftxui.cpp)
target_include_directories(ftxone PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:include>
)
target_compile_features(ftxone PUBLIC cxx_std_17)

if(MSVC)
    target_compile_options(ftxone PRIVATE /utf-8 /W3)
endif()

# ── Examples ───────────────────────────────────────────────────────────────────
option(FTXONE_BUILD_EXAMPLES "Build the bundled examples" ON)
if(FTXONE_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()
