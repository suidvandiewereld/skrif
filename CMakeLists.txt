cmake_minimum_required(VERSION 3.24)
project(skrif CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_options(/utf-8 /W3 /permissive- /EHsc)
add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX UNICODE _UNICODE WIN32_LEAN_AND_MEAN)

add_library(core STATIC
    src/core/atlas.cpp
    src/core/calendar.cpp
    src/core/canon.cpp
    src/core/intros.cpp
    src/core/library.cpp
    src/core/parallels.cpp
    src/core/readings.cpp
    src/core/search.cpp
    src/core/tradition.cpp
    src/core/userdata.cpp)

add_executable(skrif-pack src/tool/packer.cpp)
target_link_libraries(skrif-pack PRIVATE core)

add_executable(skrif-check src/tool/check.cpp)
target_link_libraries(skrif-check PRIVATE core)

add_executable(skrif-map src/tool/mapper.cpp)
target_link_libraries(skrif-map PRIVATE core)

add_executable(skrif-icon src/tool/iconer.cpp)

add_executable(skrif WIN32
    src/ui/app.cpp
    src/ui/church.cpp
    src/ui/gfx.cpp
    src/ui/map.cpp
    src/ui/pane.cpp
    src/ui/reader.cpp
    src/ui/synopsis.cpp
    res/skrif.rc)
set_source_files_properties(res/skrif.rc PROPERTIES OBJECT_DEPENDS ${CMAKE_SOURCE_DIR}/res/skrif.ico)
target_link_libraries(skrif PRIVATE core)
add_custom_command(TARGET skrif POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:skrif> ${CMAKE_SOURCE_DIR}/skrif.exe)
