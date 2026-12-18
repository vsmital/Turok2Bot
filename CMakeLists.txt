cmake_minimum_required(VERSION 3.20)
project(turok2bot C)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "turok2bot targets x64 only")
endif()

if(MSVC)
  add_compile_options(/W4 /WX /utf-8 /Zi)
  add_link_options(/DEBUG)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
add_compile_definitions(UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS)

add_library(turok2bot SHARED
  src/dll/main.c src/dll/log.c src/dll/build.c src/dll/hook.c
  src/dll/engine.c src/dll/cmd.c src/dll/frame.c src/dll/bots.c src/dll/nav.c src/dll/lifts.c src/dll/fight.c src/dll/items.c src/dll/skill.c)
target_link_libraries(turok2bot PRIVATE bcrypt)

add_executable(turok2bot-launch src/launcher/launch.c)
target_link_libraries(turok2bot-launch PRIVATE user32 advapi32)
