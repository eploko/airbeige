cmake_minimum_required(VERSION 3.20)
project(AirBeige C CXX)

# Optimise unless asked otherwise: unoptimised RSA takes about 470 ms on the G4.
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

find_package(Python3 REQUIRED COMPONENTS Interpreter)

# AirBeige contains no key: the user gives it the AirPort Express key at run
# time. The tests that sign and decrypt need the key, and so do development
# builds launched on the G4 through LaunchAPPL; for them, point
# AIRBEIGE_KEY_PEM at a PKCS#1 PEM file (tools/extract_shairport_key.py writes
# one from a shairport-sync checkout). It is compiled, as text, into the
# airbeige_dev_key library in the build directory, never into a release.
set(AIRBEIGE_KEY_PEM "" CACHE FILEPATH "AirPort Express key PEM, for tests and development builds only")
if(EXISTS "${AIRBEIGE_KEY_PEM}")
    file(READ "${AIRBEIGE_KEY_PEM}" AIRBEIGE_DEV_PEM)
    string(REPLACE "\r" "" AIRBEIGE_DEV_PEM "${AIRBEIGE_DEV_PEM}")
    string(STRIP "${AIRBEIGE_DEV_PEM}" AIRBEIGE_DEV_PEM)
    string(REPLACE "\n" "\\n\"\n\"" AIRBEIGE_DEV_PEM "${AIRBEIGE_DEV_PEM}")
    file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/generated/dev_key_pem.c" CONTENT
        "/* Generated from AIRBEIGE_KEY_PEM. The AirPort Express key: never commit, never ship. */\nconst char ab_dev_key_pem[] =\n\"${AIRBEIGE_DEV_PEM}\\n\";\n")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${AIRBEIGE_KEY_PEM}")
    add_library(airbeige_dev_key STATIC "${CMAKE_BINARY_DIR}/generated/dev_key_pem.c")
    set(AIRBEIGE_HAVE_DEV_KEY ON)
else()
    message(WARNING "AIRBEIGE_KEY_PEM is not set: the tests that need the AirPort Express key "
        "(test_crypto, test_sdp, test_session, test_airport_key, AirBeigeG4Tests, AirBeigeG4Bench) are not built.")
    set(AIRBEIGE_HAVE_DEV_KEY OFF)
endif()

# BearSSL, vendored as a git subtree. Only the directories holding what
# AirPlay needs (RSA, the big-integer code under it, SHA-1 for OAEP, and AES)
# are compiled, whole; from the static library only the objects AirBeige uses
# are linked.
file(GLOB BEARSSL_SOURCES
    third_party/bearssl/src/codec/*.c
    third_party/bearssl/src/hash/*.c
    third_party/bearssl/src/int/*.c
    third_party/bearssl/src/rsa/*.c
    third_party/bearssl/src/symcipher/*.c)
add_library(bearssl STATIC ${BEARSSL_SOURCES})
target_include_directories(bearssl PUBLIC third_party/bearssl/inc PRIVATE third_party/bearssl/src)

# Apple's ALAC codec, vendored as a git subtree. The decoder plays the stream;
# the encoder is linked only by tests, to make packets like macOS's.
set(ALAC "${CMAKE_SOURCE_DIR}/third_party/alac/codec")
add_library(alac_codec STATIC
    "${ALAC}/ALACDecoder.cpp" "${ALAC}/ALACBitUtilities.c" "${ALAC}/ag_dec.c"
    "${ALAC}/dp_dec.c" "${ALAC}/matrix_dec.c" "${ALAC}/EndianPortable.c")
target_include_directories(alac_codec SYSTEM PUBLIC "${ALAC}") # vendored headers: not held to our warnings
target_compile_options(alac_codec PRIVATE -w $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions -fno-rtti>)
add_library(alac_encoder STATIC
    "${ALAC}/ALACEncoder.cpp" "${ALAC}/ag_enc.c" "${ALAC}/dp_enc.c" "${ALAC}/matrix_enc.c")
target_link_libraries(alac_encoder PUBLIC alac_codec)
target_compile_options(alac_encoder PRIVATE -w $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions -fno-rtti>)
# The codec only recognises x86 as little-endian (EndianPortable.c) and takes
# every other CPU for big-endian, so tell it the target's real byte order.
if(CMAKE_SYSTEM_NAME MATCHES "Retro")
    target_compile_definitions(alac_codec PUBLIC TARGET_RT_BIG_ENDIAN=1)
elseif(CMAKE_C_BYTE_ORDER STREQUAL "LITTLE_ENDIAN")
    target_compile_definitions(alac_codec PUBLIC TARGET_RT_LITTLE_ENDIAN=1)
endif()

# Portable core: C, with a C++ wrapper for Apple's ALAC decoder; no Mac OS
# calls. Built for the host (unit tests)
# and for the G4 (inside the OS 9 application).
add_library(airbeige_core STATIC
    src/core/base64.c
    src/core/airplay_crypto.c
    src/core/airport_key.c
    src/core/rtsp.c
    src/core/sdp.c
    src/core/clock.c
    src/core/timeline.c
    src/core/drift.c
    src/core/volume.c
    src/core/session.c
    src/core/queue.c
    src/core/ring.c
    src/core/resend.c
    src/core/alac_decoder.cpp
)
target_include_directories(airbeige_core PUBLIC src/core)
target_link_libraries(airbeige_core PUBLIC bearssl alac_codec m) # m: pow() in volume.c, on the host and the G4

target_compile_options(airbeige_core PRIVATE -Wall -Wextra -Werror $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions -fno-rtti>)
if(CMAKE_SYSTEM_NAME MATCHES "Retro")
    add_subdirectory(src/os9)
    add_subdirectory(tests/g4)
else()
    enable_testing()
    add_subdirectory(tests)
endif()
