cmake_minimum_required(VERSION 3.24)
project(skrif CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(WIN32)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_options(/utf-8 /W3 /permissive- /EHsc)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX UNICODE _UNICODE WIN32_LEAN_AND_MEAN)
    set(PLATFORM_SOURCE src/core/platform_win.cpp src/core/claude_win.cpp)
    set(IMAGE_SOURCE src/tool/image_win.cpp)
else()
    add_compile_options(-Wall -Wno-sign-compare -Wno-unknown-pragmas -Wno-attributes)
    add_compile_definitions(_GLIBCXX_USE_CXX11_ABI=0)
    set(PLATFORM_SOURCE src/core/platform_posix.cpp src/core/claude_posix.cpp)
    set(IMAGE_SOURCE src/tool/image_png.cpp)
    find_package(Threads REQUIRED)
    find_package(PNG REQUIRED)
endif()

add_library(core STATIC
    ${PLATFORM_SOURCE}
    src/core/atlas.cpp
    src/core/calendar.cpp
    src/core/canon.cpp
    src/core/claude.cpp
    src/core/intros.cpp
    src/core/library.cpp
    src/core/notebook.cpp
    src/core/parallels.cpp
    src/core/platform.cpp
    src/core/quiz.cpp
    src/core/readings.cpp
    src/core/search.cpp
    src/core/tradition.cpp
    src/core/userdata.cpp)

if(WIN32)
    target_link_libraries(core PUBLIC winhttp)
endif()

add_executable(skrif-pack src/tool/packer.cpp)
target_link_libraries(skrif-pack PRIVATE core)

add_executable(skrif-check src/tool/check.cpp)
target_link_libraries(skrif-check PRIVATE core)

add_executable(skrif-map src/tool/mapper.cpp ${IMAGE_SOURCE})
target_link_libraries(skrif-map PRIVATE core)

add_executable(skrif-icon src/tool/iconer.cpp ${IMAGE_SOURCE})
target_link_libraries(skrif-icon PRIVATE core)

set(UI_SOURCES
    src/ui/app.cpp
    src/ui/church.cpp
    src/ui/debate.cpp
    src/ui/launch.cpp
    src/ui/map.cpp
    src/ui/notes.cpp
    src/ui/pane.cpp
    src/ui/quizview.cpp
    src/ui/reader.cpp
    src/ui/retro.cpp
    src/ui/settings.cpp
    src/ui/synopsis.cpp
    src/ui/theme.cpp)

if(WIN32)
    add_executable(skrif WIN32 ${UI_SOURCES} src/ui/win/gfx_d2d.cpp src/ui/win/main.cpp res/skrif.rc)
    set_source_files_properties(res/skrif.rc PROPERTIES OBJECT_DEPENDS ${CMAKE_SOURCE_DIR}/res/skrif.ico)
    target_link_libraries(skrif PRIVATE core)
else()
    target_link_libraries(skrif-map PRIVATE PNG::PNG)
    target_link_libraries(skrif-icon PRIVATE PNG::PNG)

    set(SKIA_DIR "" CACHE PATH "Unpacked Skia from linux/fetch-skia.sh")
    if(NOT EXISTS "${SKIA_DIR}/include/core/SkCanvas.h")
        message(FATAL_ERROR "Pass -DSKIA_DIR with the folder that linux/fetch-skia.sh prints, or run linux/build.sh.")
    endif()
    file(GLOB SKIA_OUT "${SKIA_DIR}/out/Release-linux-*")
    find_package(SDL2 REQUIRED)
    find_package(X11 REQUIRED)
    find_package(Fontconfig REQUIRED)
    find_package(OpenGL REQUIRED)

    add_executable(skrif ${UI_SOURCES} src/ui/linux/gfx_skia.cpp src/ui/linux/main.cpp)
    target_compile_definitions(skrif PRIVATE SK_RELEASE SK_GANESH SK_GL)
    target_include_directories(skrif SYSTEM PRIVATE ${SKIA_DIR} ${SDL2_INCLUDE_DIRS})
    set(SKIA_LIBS)
    foreach(name skparagraph svg skshaper skunicode_icu skunicode_core skresources skia harfbuzz icu freetype2 png zlib expat jpeg webp webp_sse41 wuffs skcms)
        list(APPEND SKIA_LIBS ${SKIA_OUT}/lib${name}.a)
    endforeach()
    target_link_libraries(skrif PRIVATE core -Wl,--start-group ${SKIA_LIBS} -Wl,--end-group ${SDL2_LIBRARIES} Fontconfig::Fontconfig OpenGL::GL X11::X11 Threads::Threads ${CMAKE_DL_LIBS})
    target_link_options(skrif PRIVATE -static-libstdc++ -static-libgcc)
endif()

add_custom_command(TARGET skrif POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:skrif> ${CMAKE_SOURCE_DIR}/$<TARGET_FILE_NAME:skrif>)
