# SPDX-License-Identifier: GPL-3.0-or-later
find_package(Qt6 REQUIRED COMPONENTS Test)

function(thumbarium_test name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE thumbarium_lib Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

thumbarium_test(tst_catalog)
thumbarium_test(tst_media)
thumbarium_test(tst_duplicates)
thumbarium_test(tst_ui)
thumbarium_test(tst_exchange)
target_compile_definitions(tst_exchange PRIVATE SAMPLES="${CMAKE_CURRENT_SOURCE_DIR}/data/exchange")
target_sources(tst_ui PRIVATE ${CMAKE_SOURCE_DIR}/icons/icons.qrc)
# it looks at the menus in all languages
target_compile_definitions(tst_ui PRIVATE TRANSLATIONS="${CMAKE_BINARY_DIR}")
add_dependencies(tst_ui thumbarium)
