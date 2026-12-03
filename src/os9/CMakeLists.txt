# The Mac OS 9 application. Built only with Retro68 (PowerPC, CFM).

# Apple's mDNSResponder core and its Mac OS 9 layer, plus our stubs for the
# wide-area DNS hooks the 2007 layer never implemented.
set(MDNS "${CMAKE_SOURCE_DIR}/third_party/mdnsresponder")
add_library(mdns STATIC
    "${MDNS}/mDNSCore/mDNS.c"
    "${MDNS}/mDNSCore/DNSCommon.c"
    "${MDNS}/mDNSCore/uDNS.c"
    "${MDNS}/mDNSCore/DNSDigest.c"
    "${MDNS}/mDNSMacOS9/mDNSMacOS9.c"
    mdns_stubs.c
    mdns_log.c)
target_include_directories(mdns PUBLIC "${MDNS}/mDNSCore" "${MDNS}/mDNSMacOS9")
target_link_libraries(mdns PUBLIC airbeige_core) # mdns_log.c uses the core's packet queue
target_compile_definitions(mdns PUBLIC MDNS_ONLYSYSTEMTASK=0 MDNS_DEBUGMSGS=0)
# The OS 9 layer reports errors with DebugStr, which freezes a Mac without
# MacsBug; route it into our log instead (mdns_log.c).
target_compile_definitions(mdns PRIVATE DebugStr=AirBeigeDebugStr)
# Unoptimised: at -O3 the 2007 OS 9 layer registers nothing and reports
# nothing (seen on the G4), probably state shared with Open Transport notifiers
# without volatile. It handles a few packets a second; speed does not matter.
target_compile_options(mdns PRIVATE -w -O0)

# For testing through LaunchAPPL: run for a fixed time and always log to a
# file next to the application ("out"). Empty: the log follows Preferences.
set(AIRBEIGE_RUN_SECONDS 0 CACHE STRING "Quit after this many seconds (0: run until Cmd-Q)")
set(AIRBEIGE_LOG_FILE "" CACHE STRING "Always log to this file next to the application, for testing (empty: as Preferences say)")

include(resources.cmake)
airbeige_ui_resources(AIRBEIGE_UI_RESOURCES)

# "AirBeige Acknowledgements", the licences as a SimpleText document to ship
# beside the application, in MacBinary as AirBeige.bin is.
set(AIRBEIGE_ACK_DOCUMENT "${CMAKE_CURRENT_BINARY_DIR}/AirBeige Acknowledgements.bin")
add_custom_command(
    OUTPUT "${AIRBEIGE_ACK_DOCUMENT}"
    COMMAND Python3::Interpreter -I "${CMAKE_SOURCE_DIR}/tools/licences_to_rez.py"
        --document "AirBeige Acknowledgements" "${AIRBEIGE_ACK_DOCUMENT}" ${AIRBEIGE_LICENCES}
    DEPENDS "${CMAKE_SOURCE_DIR}/tools/licences_to_rez.py" "${CMAKE_SOURCE_DIR}/tools/macbinary.py" ${AIRBEIGE_LICENCE_FILES}
    COMMENT "Writing AirBeige Acknowledgements"
    VERBATIM)
add_custom_target(AirBeigeAcknowledgements ALL DEPENDS "${AIRBEIGE_ACK_DOCUMENT}")

add_application(AirBeige CREATOR ABge
    main.c
    window.c
    about.c
    prefs_window.c
    measure_window.c
    measure.c
    modal.c
    strings.c
    log.c
    netinfo.c
    prefs.c
    bonjour.c
    rtsp_server.c
    rtp.c
    playback.c
    size.r
    finder.r
    ${AIRBEIGE_UI_RESOURCES})
# Retro68 writes the Finder flags as zero; the Finder reads the icon only when
# "has bundle" is set. Only the MacBinary file (AirBeige.bin) gets the flag.
add_custom_command(TARGET AirBeige_APPL POST_BUILD
    COMMAND Python3::Interpreter -I "${CMAKE_SOURCE_DIR}/tools/set_bundle_bit.py" "${CMAKE_CURRENT_BINARY_DIR}/AirBeige.bin")

# Development builds for LaunchAPPL may carry the developer's key, so they
# make no release: only a build without it packs one.
option(AIRBEIGE_EMBED_DEV_KEY "Build the AIRBEIGE_KEY_PEM key into AirBeige, for testing on the G4 only" OFF)

# The release: one StuffIt archive of the folder "AirBeige <version>", holding
# the application and AirBeige Acknowledgements, in MacBinary, as small Mac
# applications of the time shipped. It follows the application's last step,
# the "has bundle" flag set above. Its file name carries the version: the
# first string of 'vers' 1 in finder.r, the one place it is set, read again
# whenever finder.r changes; make_release.py checks it against the built
# application's own 'vers'.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/finder.r" AIRBEIGE_FINDER_R)
string(REGEX MATCH "resource 'vers' \\(1\\) {[^\"]*\"([^\"]+)\"" AIRBEIGE_VERS_MATCH "${AIRBEIGE_FINDER_R}")
if(NOT CMAKE_MATCH_1)
    message(FATAL_ERROR "finder.r: no short version string in 'vers' 1")
endif()
set(AIRBEIGE_VERSION "${CMAKE_MATCH_1}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/finder.r")
set(AIRBEIGE_RELEASE "${CMAKE_CURRENT_BINARY_DIR}/AirBeige-${AIRBEIGE_VERSION}.sit.bin")
add_custom_command(
    OUTPUT "${AIRBEIGE_RELEASE}"
    COMMAND Python3::Interpreter -I "${CMAKE_SOURCE_DIR}/tools/make_release.py" --version "${AIRBEIGE_VERSION}"
        "${AIRBEIGE_RELEASE}" "${CMAKE_CURRENT_BINARY_DIR}/AirBeige.bin" "${AIRBEIGE_ACK_DOCUMENT}"
    DEPENDS AirBeige_APPL "${CMAKE_CURRENT_BINARY_DIR}/AirBeige.bin" "${AIRBEIGE_ACK_DOCUMENT}"
        "${CMAKE_SOURCE_DIR}/tools/make_release.py" "${CMAKE_SOURCE_DIR}/tools/macbinary.py"
    COMMENT "Packing AirBeige-${AIRBEIGE_VERSION}.sit.bin"
    VERBATIM)
if(NOT AIRBEIGE_EMBED_DEV_KEY)
    add_custom_target(AirBeigeRelease ALL DEPENDS "${AIRBEIGE_RELEASE}")
endif()

target_compile_definitions(AirBeige PRIVATE AIRBEIGE_RUN_SECONDS=${AIRBEIGE_RUN_SECONDS})
if(AIRBEIGE_LOG_FILE)
    target_compile_definitions(AirBeige PRIVATE "AIRBEIGE_LOG_FILE=\"${AIRBEIGE_LOG_FILE}\"")
endif()
if(AIRBEIGE_EMBED_DEV_KEY)
    if(NOT AIRBEIGE_HAVE_DEV_KEY)
        message(FATAL_ERROR "AIRBEIGE_EMBED_DEV_KEY needs AIRBEIGE_KEY_PEM")
    endif()
    target_compile_definitions(AirBeige PRIVATE AIRBEIGE_DEV_KEY=1)
    target_link_libraries(AirBeige airbeige_dev_key)
endif()
target_compile_options(AirBeige PRIVATE -Wall -Wextra -Werror)
target_link_libraries(AirBeige airbeige_core mdns
    -lOpenTransportAppPPC -lOpenTransportLib -lOpenTptInternetLib
    -lOpenTptUtilsAppPPC -lOpenTransportUtilLib -lUnicodeConverter -lTextCommon -lSoundLib
    -lAppearanceLib -lDragLib -lNavigationLib -lIconServicesLib)
