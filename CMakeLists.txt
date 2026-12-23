cmake_minimum_required(VERSION 3.20)
project(gantt VERSION 0.2.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(GANTT_TESTS "Compilar os testes do núcleo" ON)
# Tamanho máximo do executável (SDD RNF-02): o build falha acima disso.
set(GANTT_MAX_EXE_BYTES 512000 CACHE STRING "Limite de tamanho do gantt.exe em bytes")

# ---------------------------------------------------------------- núcleo portátil
add_library(gantt_core STATIC
  src/core/date.cpp
  src/core/text.cpp
  src/core/color.cpp
  src/core/model.cpp
  src/core/predtext.cpp
  src/core/schedule.cpp
  src/core/gantt_file.cpp
  src/core/history.cpp
  src/core/edit.cpp
  src/core/clip.cpp
  src/core/resources.cpp
  src/core/xml.cpp
  src/core/mspdi.cpp
  src/core/html.cpp
)
target_include_directories(gantt_core PUBLIC src)

if(MSVC)
  # Hybrid CRT: vcruntime estático + UCRT do Windows (ucrtbase.dll), sem VC++ Redistributable.
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  set_property(TARGET gantt_core PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  set(GANTT_CXX_FLAGS /W4 /permissive- /utf-8 /Zc:__cplusplus /EHsc /GR- /DUNICODE /D_UNICODE
      $<$<NOT:$<CONFIG:Debug>>:/O1 /GL /Gy /Gw>)
else()
  set(GANTT_CXX_FLAGS -Wall -Wextra -Wno-missing-field-initializers -DUNICODE -D_UNICODE $<$<NOT:$<CONFIG:Debug>>:-Os -ffunction-sections -fdata-sections>)
endif()
target_compile_options(gantt_core PRIVATE ${GANTT_CXX_FLAGS})

# ---------------------------------------------------------------- testes
if(GANTT_TESTS)
  enable_testing()
  add_executable(gantt_tests tests/test_main.cpp tests/test_core.cpp tests/test_mspdi.cpp tests/test_html.cpp tests/test_clip.cpp)
  target_link_libraries(gantt_tests PRIVATE gantt_core)
  target_compile_options(gantt_tests PRIVATE ${GANTT_CXX_FLAGS})
  if(MSVC)
    set_property(TARGET gantt_tests PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  endif()
  add_test(NAME nucleo COMMAND gantt_tests)
endif()

# ---------------------------------------------------------------- programa Windows
if(WIN32)
  add_executable(gantt WIN32
    src/win/main.cpp
    src/win/grid_view.cpp
    src/win/chart_view.cpp
    src/win/renderer.cpp
    src/win/print.cpp
    src/win/dialogs.cpp
    src/win/config.cpp
    src/res/gantt.rc
  )
  target_link_libraries(gantt PRIVATE gantt_core user32 gdi32 comctl32 comdlg32 shell32 ole32 winspool)
  target_compile_options(gantt PRIVATE ${GANTT_CXX_FLAGS})
  target_compile_definitions(gantt PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00 WINVER=0x0A00)
  if(MSVC)
    set_property(TARGET gantt PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    # O manifesto vem do .rc; o vinculador não gera outro.
    target_link_options(gantt PRIVATE /MANIFEST:NO /SUBSYSTEM:WINDOWS
      $<$<NOT:$<CONFIG:Debug>>:/LTCG /OPT:REF /OPT:ICF /NODEFAULTLIB:libucrt.lib ucrt.lib>
      $<$<CONFIG:Debug>:/NODEFAULTLIB:libucrtd.lib ucrtd.lib>)
  else()
    # MinGW: útil para desenvolvimento; o binário de entrega é o do MSVC.
    target_link_options(gantt PRIVATE -municode -static -s -Wl,--gc-sections)
  endif()

  add_custom_command(TARGET gantt POST_BUILD
    COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:gantt> -DMAX=${GANTT_MAX_EXE_BYTES}
            -P ${CMAKE_SOURCE_DIR}/cmake/check_size.cmake
    VERBATIM)
endif()
