function(airbeige_test name)
    add_executable(${name} ${name}.c)
    target_link_libraries(${name} airbeige_core)
    target_compile_options(${name} PRIVATE -Wall -Wextra -Werror)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

airbeige_test(test_base64)
airbeige_test(test_crypto)
