cmake_minimum_required(VERSION 3.21)
project(ModStore LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# The C runtime goes inside the DLL, so a player has nothing else to install.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_compile_definitions(UNICODE _UNICODE NOMINMAX _CRT_SECURE_NO_WARNINGS "$<$<COMPILE_LANGUAGE:CXX>:WIN32_LEAN_AND_MEAN>")
# /Brepro: the same source gives the same file. /EHsc with __try blocks kept in functions without C++ objects.
add_compile_options(/utf-8 /Brepro "$<$<COMPILE_LANGUAGE:CXX>:/W4;/EHsc;/permissive->")
add_link_options(/Brepro)

# Everything except DllMain, so the tests can use it without the game.
file(GLOB CORE_SOURCES CONFIGURE_DEPENDS src/app.cpp src/core/*.cpp src/game/*.cpp src/ui/*.cpp src/screens/*.cpp src/net/*.cpp src/store/*.cpp)
add_library(modstore_core STATIC ${CORE_SOURCES} third_party/monocypher/monocypher.c third_party/monocypher/monocypher-ed25519.c
    third_party/miniz/miniz.c)
target_include_directories(modstore_core PUBLIC src)
target_include_directories(modstore_core SYSTEM PUBLIC third_party third_party/monocypher)
target_link_libraries(modstore_core PUBLIC user32 gdi32 d2d1 dwrite winhttp bcrypt ole32 windowscodecs)

add_library(ModStore SHARED src/main.cpp)
target_link_libraries(ModStore PRIVATE modstore_core)

file(GLOB TEST_SOURCES CONFIGURE_DEPENDS tests/*.cpp)
add_executable(modstore_tests ${TEST_SOURCES})
target_link_libraries(modstore_tests PRIVATE modstore_core)
# Stand-ins for ViceHook and a mod it loads, for the test of changes without a restart.
add_library(standin_hook MODULE tests/standin/hook.cpp)
add_library(standin_mod MODULE tests/standin/mod.cpp)
set_target_properties(standin_mod PROPERTIES SUFFIX ".asi")
add_dependencies(modstore_tests standin_hook standin_mod)

# For whoever releases the store: makes the key, and signs with it.
add_executable(modstore_sign tools/sign.cpp)
target_link_libraries(modstore_sign PRIVATE modstore_core)

# The store in an ordinary window, without the game: for looking at the design.
add_executable(modstore_preview preview/main.cpp)
target_link_libraries(modstore_preview PRIVATE modstore_core)
