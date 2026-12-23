# SPDX-License-Identifier: GPL-3.0-or-later
find_package(Qt6 REQUIRED COMPONENTS Test)

function(thumbarium_test name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE thumbarium_lib Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

thumbarium_test(tst_catalog)
