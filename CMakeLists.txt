cmake_minimum_required(VERSION 3.10)
project(AirBeige C CXX)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Portable core: plain C, no Mac OS calls. Built for the host (unit tests)
# and for the G4 (inside the OS 9 application).
add_library(airbeige_core STATIC
    src/core/base64.c
)
target_include_directories(airbeige_core PUBLIC src/core)

if(NOT CMAKE_SYSTEM_NAME MATCHES "Retro")
    target_compile_options(airbeige_core PRIVATE -Wall -Wextra -Werror)
    enable_testing()
    add_subdirectory(tests)
endif()
