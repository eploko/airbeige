cmake_minimum_required(VERSION 3.10)
project(AirBeige C CXX)

# Optimise unless asked otherwise: unoptimised RSA takes about 470 ms on the G4.
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

# The AirPort Express key is not in the repository. Point AIRBEIGE_KEY_PEM at a
# PKCS#1 PEM file; tools/extract_shairport_key.py writes one from a
# shairport-sync checkout. The C version is generated into the build directory.
set(AIRBEIGE_KEY_PEM "" CACHE FILEPATH "AirPort Express private key (PKCS#1 PEM)")
if(NOT EXISTS "${AIRBEIGE_KEY_PEM}")
    message(FATAL_ERROR
        "AIRBEIGE_KEY_PEM must point at the AirPort Express key PEM file.\n"
        "Create one with: python3 tools/extract_shairport_key.py <shairport-sync source dir> <key.pem>\n"
        "then configure with -DAIRBEIGE_KEY_PEM=<key.pem>")
endif()
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(AIRBEIGE_KEY_C "${CMAKE_BINARY_DIR}/generated/airport_key.c")
add_custom_command(
    OUTPUT "${AIRBEIGE_KEY_C}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/generated"
    COMMAND Python3::Interpreter -I "${CMAKE_SOURCE_DIR}/tools/gen_key_c.py" "${AIRBEIGE_KEY_PEM}" "${AIRBEIGE_KEY_C}"
    DEPENDS "${AIRBEIGE_KEY_PEM}" "${CMAKE_SOURCE_DIR}/tools/gen_key_c.py"
    COMMENT "Generating the AirPort Express key")

# BearSSL, vendored as a git subtree. Only the parts AirPlay needs: RSA, the
# big-integer code under it, SHA-1 for OAEP, and AES.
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

# Portable core: plain C, no Mac OS calls. Built for the host (unit tests)
# and for the G4 (inside the OS 9 application).
add_library(airbeige_core STATIC
    src/core/base64.c
    src/core/airplay_crypto.c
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
    "${AIRBEIGE_KEY_C}"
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
