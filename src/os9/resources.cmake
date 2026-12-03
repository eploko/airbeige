# The generated resources AirBeige's interface needs: the wording and menus
# (ui.r, turned into Mac Roman escapes), the icon family (from icons/) and
# the licences, kept inside the application so their notices travel with
# every copy of it.
# Each directory that builds an application with them gets its own copies,
# since CMake only tracks generated files within one directory.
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
    set(tp "${CMAKE_SOURCE_DIR}/third_party")
    add_custom_command(
        OUTPUT "${ack_r}"
        COMMAND Python3::Interpreter -I "${CMAKE_SOURCE_DIR}/tools/licences_to_rez.py" "${ack_r}"
            "AirBeige=${CMAKE_SOURCE_DIR}/LICENSE"
            "BearSSL=${tp}/bearssl/LICENSE.txt"
            "Apple Lossless Audio Codec=${tp}/alac/LICENSE"
            "mDNSResponder=${tp}/mdnsresponder/LICENSE"
        DEPENDS "${CMAKE_SOURCE_DIR}/tools/licences_to_rez.py" "${CMAKE_SOURCE_DIR}/LICENSE"
            "${tp}/bearssl/LICENSE.txt" "${tp}/alac/LICENSE" "${tp}/mdnsresponder/LICENSE"
        COMMENT "Gathering the licences for Acknowledgements")
    set(${out_var} "${ui_r}" "${icons_r}" "${ack_r}" PARENT_SCOPE)
endfunction()
