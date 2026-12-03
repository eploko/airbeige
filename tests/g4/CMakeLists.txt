# G4 builds of the host tests: the same sources, run on big-endian PowerPC
# under Mac OS 9 through LaunchAPPL. Results come back in the "out" file.
set(HOST_TESTS test_base64 test_crypto test_rtsp test_sdp test_clock test_timeline test_volume test_session test_queue test_alac test_ring test_resend test_airport_key)
set(G4_TEST_SOURCES run_all.c)
foreach(test ${HOST_TESTS})
    set(source "${CMAKE_SOURCE_DIR}/tests/${test}.c")
    list(APPEND G4_TEST_SOURCES "${source}")
    set_source_files_properties("${source}" PROPERTIES COMPILE_DEFINITIONS "main=${test}_main")
endforeach()

# These two sign and decrypt, so they need the key (AIRBEIGE_KEY_PEM).
if(AIRBEIGE_HAVE_DEV_KEY)
    add_application(AirBeigeG4Tests ${G4_TEST_SOURCES} "${CMAKE_SOURCE_DIR}/tests/alac_encode.cpp")
    target_include_directories(AirBeigeG4Tests PRIVATE "${CMAKE_SOURCE_DIR}/tests")
    target_link_libraries(AirBeigeG4Tests airbeige_core alac_encoder airbeige_dev_key)

    # Timings and the Open Transport hardware address, on the real G4.
    add_application(AirBeigeG4Bench bench.c)
    target_link_libraries(AirBeigeG4Bench airbeige_core airbeige_dev_key -lOpenTransportAppPPC -lOpenTransportLib -lOpenTptInternetLib)
endif()

# The UDP side of a session against a fake sender on the G4's own address.
add_application(AirBeigeG4Loopback CONSOLE
    loopback.c
    "${CMAKE_SOURCE_DIR}/tests/alac_encode.cpp"
    "${CMAKE_SOURCE_DIR}/src/os9/rtp.c"
    "${CMAKE_SOURCE_DIR}/src/os9/log.c"
    "${CMAKE_SOURCE_DIR}/src/os9/netinfo.c"
    "${CMAKE_SOURCE_DIR}/src/os9/size.r")
target_include_directories(AirBeigeG4Loopback PRIVATE "${CMAKE_SOURCE_DIR}/src/os9" "${CMAKE_SOURCE_DIR}/tests")
target_link_libraries(AirBeigeG4Loopback airbeige_core alac_encoder -lOpenTransportAppPPC -lOpenTransportLib -lOpenTptInternetLib)

# The same, playing the ring through the Sound Manager (muted) at the deadlines.
add_application(AirBeigeG4Playback CONSOLE
    loopback.c
    "${CMAKE_SOURCE_DIR}/tests/alac_encode.cpp"
    "${CMAKE_SOURCE_DIR}/src/os9/rtp.c"
    "${CMAKE_SOURCE_DIR}/src/os9/playback.c"
    "${CMAKE_SOURCE_DIR}/src/os9/log.c"
    "${CMAKE_SOURCE_DIR}/src/os9/netinfo.c"
    "${CMAKE_SOURCE_DIR}/src/os9/size.r")
target_compile_definitions(AirBeigeG4Playback PRIVATE PLAYBACK_TEST)
target_include_directories(AirBeigeG4Playback PRIVATE "${CMAKE_SOURCE_DIR}/src/os9" "${CMAKE_SOURCE_DIR}/tests")
target_link_libraries(AirBeigeG4Playback airbeige_core alac_encoder -lOpenTransportAppPPC -lOpenTransportLib -lOpenTptInternetLib -lSoundLib)

# Two hours of the muted playback test (plan step 7).
add_application(AirBeigeG4Soak CONSOLE
    loopback.c
    "${CMAKE_SOURCE_DIR}/tests/alac_encode.cpp"
    "${CMAKE_SOURCE_DIR}/src/os9/rtp.c"
    "${CMAKE_SOURCE_DIR}/src/os9/playback.c"
    "${CMAKE_SOURCE_DIR}/src/os9/log.c"
    "${CMAKE_SOURCE_DIR}/src/os9/netinfo.c"
    "${CMAKE_SOURCE_DIR}/src/os9/size.r")
target_compile_definitions(AirBeigeG4Soak PRIVATE PLAYBACK_TEST RUN_SECONDS=7200)
target_include_directories(AirBeigeG4Soak PRIVATE "${CMAKE_SOURCE_DIR}/src/os9" "${CMAKE_SOURCE_DIR}/tests")
target_link_libraries(AirBeigeG4Soak airbeige_core alac_encoder -lOpenTransportAppPPC -lOpenTransportLib -lOpenTptInternetLib -lSoundLib)

# The ring comparison with one packet in 50 lost and recovered by resend requests.
add_application(AirBeigeG4Loss CONSOLE
    loopback.c
    "${CMAKE_SOURCE_DIR}/tests/alac_encode.cpp"
    "${CMAKE_SOURCE_DIR}/src/os9/rtp.c"
    "${CMAKE_SOURCE_DIR}/src/os9/log.c"
    "${CMAKE_SOURCE_DIR}/src/os9/netinfo.c"
    "${CMAKE_SOURCE_DIR}/src/os9/size.r")
target_compile_definitions(AirBeigeG4Loss PRIVATE DROP_EVERY=50)
target_include_directories(AirBeigeG4Loss PRIVATE "${CMAKE_SOURCE_DIR}/src/os9" "${CMAKE_SOURCE_DIR}/tests")
target_link_libraries(AirBeigeG4Loss airbeige_core alac_encoder -lOpenTransportAppPPC -lOpenTransportLib -lOpenTptInternetLib)

# The muted playback test with the receiver's event loop stalled for 10 s (plan step 9).
add_application(AirBeigeG4Stall CONSOLE
    loopback.c
    "${CMAKE_SOURCE_DIR}/tests/alac_encode.cpp"
    "${CMAKE_SOURCE_DIR}/src/os9/rtp.c"
    "${CMAKE_SOURCE_DIR}/src/os9/playback.c"
    "${CMAKE_SOURCE_DIR}/src/os9/log.c"
    "${CMAKE_SOURCE_DIR}/src/os9/netinfo.c"
    "${CMAKE_SOURCE_DIR}/src/os9/size.r")
target_compile_definitions(AirBeigeG4Stall PRIVATE PLAYBACK_TEST STALL_TEST)
target_include_directories(AirBeigeG4Stall PRIVATE "${CMAKE_SOURCE_DIR}/src/os9" "${CMAKE_SOURCE_DIR}/tests")
target_link_libraries(AirBeigeG4Stall airbeige_core alac_encoder -lOpenTransportAppPPC -lOpenTransportLib -lOpenTptInternetLib -lSoundLib)

# The preferences file: key, settings and log alias across relaunches, renames and damage.
add_application(AirBeigeG4Prefs CONSOLE
    prefs_test.c
    "${CMAKE_SOURCE_DIR}/src/os9/prefs.c"
    "${CMAKE_SOURCE_DIR}/src/os9/log.c"
    "${CMAKE_SOURCE_DIR}/src/os9/size.r")
target_include_directories(AirBeigeG4Prefs PRIVATE "${CMAKE_SOURCE_DIR}/src/os9")
target_compile_options(AirBeigeG4Prefs PRIVATE -Wall -Wextra -Werror)

# The log writer: the user's log appended with CR line ends, test logs emptied with LF.
add_application(AirBeigeG4Log CONSOLE
    log_test.c
    "${CMAKE_SOURCE_DIR}/src/os9/log.c"
    "${CMAKE_SOURCE_DIR}/src/os9/size.r")
target_include_directories(AirBeigeG4Log PRIVATE "${CMAKE_SOURCE_DIR}/src/os9")
target_compile_options(AirBeigeG4Log PRIVATE -Wall -Wextra -Werror)

# The window, dialogs and alerts in each state, drawn on the G4, measured and
# sent back as pixels, with their menus and Balloon Help checked.
include("${CMAKE_SOURCE_DIR}/src/os9/resources.cmake")
airbeige_ui_resources(G4_UI_RESOURCES)
add_application(AirBeigeG4Windows
    windows_test.c
    snapshot.c
    "${CMAKE_SOURCE_DIR}/src/os9/window.c"
    "${CMAKE_SOURCE_DIR}/src/os9/about.c"
    "${CMAKE_SOURCE_DIR}/src/os9/prefs_window.c"
    "${CMAKE_SOURCE_DIR}/src/os9/measure_window.c"
    "${CMAKE_SOURCE_DIR}/src/os9/measure.c"
    "${CMAKE_SOURCE_DIR}/src/os9/modal.c"
    "${CMAKE_SOURCE_DIR}/src/os9/prefs.c"
    "${CMAKE_SOURCE_DIR}/src/os9/log.c"
    "${CMAKE_SOURCE_DIR}/src/os9/strings.c"
    "${CMAKE_SOURCE_DIR}/src/os9/size.r"
    "${CMAKE_SOURCE_DIR}/src/os9/finder.r"
    ${G4_UI_RESOURCES})
target_include_directories(AirBeigeG4Windows PRIVATE "${CMAKE_SOURCE_DIR}/src/os9")
target_compile_options(AirBeigeG4Windows PRIVATE -Wall -Wextra -Werror)
target_link_libraries(AirBeigeG4Windows -lAppearanceLib -lDragLib -lNavigationLib -lIconServicesLib -lSoundLib)

# The sound output delay with line out cabled to line in: measure.c, and the
# Measure Output Delay dialog driven as a user would. Needs the cable.
add_application(AirBeigeG4Latency
    latency.c
    "${CMAKE_SOURCE_DIR}/src/os9/measure.c"
    "${CMAKE_SOURCE_DIR}/src/os9/measure_window.c"
    "${CMAKE_SOURCE_DIR}/src/os9/modal.c"
    "${CMAKE_SOURCE_DIR}/src/os9/strings.c"
    "${CMAKE_SOURCE_DIR}/src/os9/log.c"
    "${CMAKE_SOURCE_DIR}/src/os9/size.r"
    ${G4_UI_RESOURCES})
target_include_directories(AirBeigeG4Latency PRIVATE "${CMAKE_SOURCE_DIR}/src/os9")
target_compile_options(AirBeigeG4Latency PRIVATE -Wall -Wextra -Werror)
target_link_libraries(AirBeigeG4Latency -lAppearanceLib -lIconServicesLib -lSoundLib)
