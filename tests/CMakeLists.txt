function(airbeige_test name)
    add_executable(${name} ${name}.c)
    target_link_libraries(${name} airbeige_core)
    target_compile_options(${name} PRIVATE -Wall -Wextra -Werror)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

airbeige_test(test_base64)
airbeige_test(test_rtsp)
airbeige_test(test_clock)
airbeige_test(test_timeline)
airbeige_test(test_volume)
airbeige_test(test_queue)
airbeige_test(test_ring)
airbeige_test(test_resend)

# The tests that sign or decrypt with the AirPort Express key (see AIRBEIGE_KEY_PEM).
if(AIRBEIGE_HAVE_DEV_KEY)
    foreach(test test_crypto test_sdp test_session test_airport_key)
        airbeige_test(${test})
        target_link_libraries(${test} airbeige_dev_key)
    endforeach()
endif()

# ALAC round trips need Apple's encoder.
add_executable(test_alac test_alac.c alac_encode.cpp)
target_link_libraries(test_alac airbeige_core alac_encoder)
target_compile_options(test_alac PRIVATE -Wall -Wextra -Werror $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions -fno-rtti>)
add_test(NAME test_alac COMMAND test_alac)

# The icon converter: palettes as the G4 reports them, exact pixels, bad input refused.
add_test(NAME test_png_to_icons COMMAND Python3::Interpreter -I "${CMAKE_SOURCE_DIR}/tests/test_png_to_icons.py")
# The licence gatherer: the shipped document and the resource hold the same text.
add_test(NAME test_licences COMMAND Python3::Interpreter -I "${CMAKE_SOURCE_DIR}/tests/test_licences.py")

# The release packer: every CRC and length StuffIt checks, and files that come out as they went in.
add_test(NAME test_release COMMAND Python3::Interpreter -I "${CMAKE_SOURCE_DIR}/tests/test_release.py")
