cmake_minimum_required(VERSION 3.20)
project(AudioDeviceSwitcher VERSION 3.0.2 LANGUAGES CXX RC)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Use a 64-bit Windows toolchain.")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_definitions(UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX
                        WINVER=0x0A00 _WIN32_WINNT=0x0A00)
if(MINGW)
    set(size_flag -Os)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 12)
        set(size_flag -Oz)
    endif()
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic;-ffunction-sections;-fdata-sections>"
                        "$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<CONFIG:Release>>:${size_flag}>")
    add_link_options(-static -Wl,--gc-sections "$<$<CONFIG:Release>:-s>")
elseif(MSVC)
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/W4;/utf-8;/permissive->")
endif()

function(use_app_manifest target)
    if(MINGW)
        set(filter "${CMAKE_CURRENT_SOURCE_DIR}/res/manifest.ld")
        target_link_options(${target} PRIVATE "LINKER:-T,${filter}")
        set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${filter}")
    elseif(MSVC)
        # The resource already includes the DPI-aware application manifest.
        target_link_options(${target} PRIVATE /MANIFEST:NO)
    endif()
endfunction()

function(add_switcher target description)
    set(resource "${CMAKE_CURRENT_BINARY_DIR}/${target}.rc")
    configure_file(res/resource.rc.in "${resource}" @ONLY)
    set_source_files_properties("${resource}" PROPERTIES
        OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/res/app.manifest;${CMAKE_CURRENT_SOURCE_DIR}/res/icon.ico")
    add_executable(${target} WIN32 ${ARGN} src/audio.cpp src/tray.cpp src/startup.cpp
                   src/icon.cpp src/menu.cpp src/menu_surface.cpp src/drawing.cpp src/flymenu.cpp "${resource}")
    # windres can split -I paths at spaces. The generated RC uses absolute paths.
    target_include_directories(${target} PRIVATE
        "$<$<COMPILE_LANGUAGE:CXX>:${CMAKE_CURRENT_SOURCE_DIR}/src;${CMAKE_CURRENT_SOURCE_DIR}/res>")
    target_link_libraries(${target} PRIVATE ole32 shell32 advapi32 user32 gdi32 shcore comctl32 d2d1 dwrite)
    use_app_manifest(${target})
    if(MINGW)
        set_property(TARGET ${target} PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
        target_link_options(${target} PRIVATE -municode)
    endif()
    install(TARGETS ${target} RUNTIME DESTINATION .)
endfunction()

add_switcher(AudioDeviceSwitcher "Audio Device Switcher"
    src/main.cpp src/worker.cpp src/panel.cpp src/model.cpp src/theme.cpp)
target_link_libraries(AudioDeviceSwitcher PRIVATE dwmapi)
add_switcher(AudioDeviceSwitcherLite "Audio Device Switcher Lite" src/lite.cpp)
target_compile_definitions(AudioDeviceSwitcherLite PRIVATE ADS_LITE=1)
if(MINGW)
    target_compile_options(AudioDeviceSwitcherLite PRIVATE
        "$<$<COMPILE_LANGUAGE:CXX>:-fno-rtti;-fno-exceptions;-fno-threadsafe-statics>")
    # Lite uses only Win32 and the system UCRT. No global C++ constructors.
    target_link_options(AudioDeviceSwitcherLite PRIVATE -nostdlib "LINKER:--entry,liteStart")
    target_link_libraries(AudioDeviceSwitcherLite PRIVATE gcc ucrtbase kernel32)
endif()

include(CTest)
if(BUILD_TESTING)
    function(add_switcher_test name)
        add_executable(${name}_tests tests/${name}_tests.cpp ${ARGN})
        target_include_directories(${name}_tests PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:${CMAKE_CURRENT_SOURCE_DIR}/src>")
        target_link_libraries(${name}_tests PRIVATE user32)
        add_test(NAME ${name} COMMAND ${name}_tests)
    endfunction()

    add_switcher_test(model src/model.cpp src/theme.cpp)
    target_link_libraries(model_tests PRIVATE dwmapi advapi32)
    add_switcher_test(worker src/worker.cpp)
    target_link_libraries(worker_tests PRIVATE ole32)
    add_switcher_test(lite)
    target_link_libraries(lite_tests PRIVATE ole32)
    add_switcher_test(menu src/menu_surface.cpp src/drawing.cpp)
    target_link_libraries(menu_tests PRIVATE ole32 gdi32 d2d1 dwrite)
    # The panel's tooltips use the same Common Controls v6 manifest as the app.
    add_switcher_test(panel src/panel.cpp src/drawing.cpp
        src/theme.cpp "${CMAKE_CURRENT_BINARY_DIR}/AudioDeviceSwitcher.rc")
    target_link_libraries(panel_tests PRIVATE gdi32 shcore comctl32 dwmapi advapi32 d2d1 dwrite)
    use_app_manifest(panel_tests)
    add_test(NAME startup COMMAND AudioDeviceSwitcher --self-test)
    add_test(NAME startup_lite COMMAND AudioDeviceSwitcherLite --self-test)
    set_tests_properties(worker lite panel startup startup_lite PROPERTIES TIMEOUT 15)
endif()
