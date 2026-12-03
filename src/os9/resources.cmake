# The generated resources AirBeige's interface needs: the menus, dialogs,
# wording and Balloon Help (ui.r, turned into Mac Roman escapes), the icon family (from icons/) and
# the licences, kept inside the application so their notices travel with
# every copy of it.
# Each directory that builds an application with them gets its own copies,
# since CMake only tracks generated files within one directory.

# The licences of the code in AirBeige, each under its component's name: built
# into the application, and shipped beside it as "AirBeige Acknowledgements".
set(AIRBEIGE_LICENCES
    "AirBeige=${CMAKE_SOURCE_DIR}/LICENSE"
    "BearSSL=${CMAKE_SOURCE_DIR}/third_party/bearssl/LICENSE.txt"
    "Apple Lossless Audio Codec=${CMAKE_SOURCE_DIR}/third_party/alac/LICENSE"
    "mDNSResponder=${CMAKE_SOURCE_DIR}/third_party/mdnsresponder/LICENSE"
    "mDNSResponder's MD5 code=${CMAKE_SOURCE_DIR}/third_party/notices/mDNSResponder-MD5.txt")
set(AIRBEIGE_LICENCE_FILES
    "${CMAKE_SOURCE_DIR}/LICENSE"
    "${CMAKE_SOURCE_DIR}/third_party/bearssl/LICENSE.txt"
    "${CMAKE_SOURCE_DIR}/third_party/alac/LICENSE"
    "${CMAKE_SOURCE_DIR}/third_party/mdnsresponder/LICENSE"
    "${CMAKE_SOURCE_DIR}/third_party/notices/mDNSResponder-MD5.txt")

function(airbeige_ui_resources out_var)
    set(os9 "${CMAKE_SOURCE_DIR}/src/os9")
    set(ui_r "${CMAKE_CURRENT_BINARY_DIR}/ui.r")
    set(icons_r "${CMAKE_CURRENT_BINARY_DIR}/icons.r")
    add_custom_command(
        OUTPUT "${ui_r}"
        COMMAND Python3::Interpreter -I "${CMAKE_SOURCE_DIR}/tools/rez_macroman.py" "${os9}/ui.r" "${ui_r}"
        DEPENDS "${CMAKE_SOURCE_DIR}/tools/rez_macroman.py" "${os9}/ui.r"
        COMMENT "Converting AirBeige's wording to Mac Roman")
    add_custom_command(
        OUTPUT "${icons_r}"
        COMMAND Python3::Interpreter -I "${CMAKE_SOURCE_DIR}/tools/png_to_icons.py"
            "${os9}/icons/airbeige-32.png" "${os9}/icons/airbeige-16.png" "${icons_r}"
        DEPENDS "${CMAKE_SOURCE_DIR}/tools/png_to_icons.py" "${os9}/icons/airbeige-32.png" "${os9}/icons/airbeige-16.png"
        COMMENT "Generating AirBeige's icon resources")
    set(ack_r "${CMAKE_CURRENT_BINARY_DIR}/acknowledgements.r")
    add_custom_command(
        OUTPUT "${ack_r}"
        COMMAND Python3::Interpreter -I "${CMAKE_SOURCE_DIR}/tools/licences_to_rez.py" "${ack_r}" ${AIRBEIGE_LICENCES}
        DEPENDS "${CMAKE_SOURCE_DIR}/tools/licences_to_rez.py" ${AIRBEIGE_LICENCE_FILES}
        COMMENT "Gathering the licences into the application"
        VERBATIM)
    set(${out_var} "${ui_r}" "${icons_r}" "${ack_r}" PARENT_SCOPE)
endfunction()
