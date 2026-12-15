cmake_minimum_required(VERSION 3.20)
project(Molbert C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

include(FetchContent)
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(SDL3  GIT_REPOSITORY https://github.com/libsdl-org/SDL.git GIT_TAG release-3.4.8 GIT_SHALLOW TRUE)
FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/ocornut/imgui.git GIT_TAG v1.93.1 GIT_SHALLOW TRUE)
FetchContent_Declare(stb   GIT_REPOSITORY https://github.com/nothings/stb.git GIT_TAG 6b5799bae8a1fe3792691ef4b72ae26434c3e799)
FetchContent_Declare(nanosvg GIT_REPOSITORY https://github.com/memononen/nanosvg.git GIT_TAG 239e102ec2c691f2902e20ace2ed36ee4a35cfe6 SOURCE_SUBDIR none)
# FreeType: шрифт интерфейса с хинтингом — текст чёткий, не «мыльный» на любом масштабе
set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(freetype GIT_REPOSITORY https://github.com/freetype/freetype.git GIT_TAG VER-2-13-3 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(SDL3 imgui stb nanosvg freetype)

# Шрифты интерфейса (Inter, JetBrains Mono — лицензия OFL) встраиваются в exe
set(FONTS_CPP ${CMAKE_BINARY_DIR}/fonts_embed.cpp)
file(GLOB FONT_FILES ${CMAKE_SOURCE_DIR}/res/fonts/*.ttf)
add_custom_command(OUTPUT ${FONTS_CPP}
  COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_SOURCE_DIR}/res/fonts -DOUT=${FONTS_CPP} -P ${CMAKE_SOURCE_DIR}/cmake/embed_fonts.cmake
  DEPENDS ${FONT_FILES} ${CMAKE_SOURCE_DIR}/cmake/embed_fonts.cmake COMMENT "Встраиваю шрифты")
add_executable(molbert WIN32 ${FONTS_CPP}
  src/main.cpp src/ui.cpp src/engine.cpp src/gl.cpp src/settings.cpp src/stb_impl.cpp src/abr.cpp src/ui_brush.cpp src/ui_settings.cpp src/palette.cpp src/navigator.cpp src/datadir.cpp src/brushimport.cpp src/vector.cpp src/mixer.cpp
  ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
  src/third_party/imgui_freetype.cpp)   # копия с передискретизацией и гаммой (см. заголовок файла)
target_compile_definitions(molbert PRIVATE IMGUI_ENABLE_FREETYPE)
if(WIN32)
  target_sources(molbert PRIVATE res/molbert.rc)
  target_link_libraries(molbert PRIVATE urlmon ole32 uuid shell32 mfplat mfreadwrite mfuuid)   # ссылки из браузера; ярлыки при установке
endif()
target_include_directories(molbert PRIVATE src ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends ${imgui_SOURCE_DIR}/misc/freetype ${stb_SOURCE_DIR} ${nanosvg_SOURCE_DIR}/src)
target_link_libraries(molbert PRIVATE SDL3::SDL3-static freetype)
set_target_properties(molbert PROPERTIES OUTPUT_NAME "Molbert")
if(MSVC)
  target_link_options(molbert PRIVATE /MANIFEST:NO)   # свой манифест в res/molbert.rc: современные диалоги Windows и чёткость на любом DPI
  target_compile_options(molbert PRIVATE /utf-8 /W3)
  target_compile_definitions(molbert PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
endif()
