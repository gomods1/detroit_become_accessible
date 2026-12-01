cmake_minimum_required(VERSION 3.20)
project(DetroitAccess C CXX)
# x64 only: dinput8.dll (proxy + whole mod), loaded by DetroitBecomeHuman.exe from the game folder.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")  # static CRT: nothing to redistribute
add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/W3> /utf-8)
# Development helpers (dev_cmd.txt channel, dev_flags.txt, Ctrl+Shift+F12): never in a release build (START_HERE
# section 1 / 19). Release: cmake -S . -B build-release -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DDBHA_DEV=OFF
option(DBHA_DEV "Build the development helpers" ON)
if(DBHA_DEV)
    add_compile_definitions(DBHA_DEV=1)
endif()

file(GLOB MOD_SOURCES CONFIGURE_DEPENDS src/*.cpp src/core/*.cpp src/game/*.cpp src/features/*.cpp)
add_library(dbhaccess SHARED ${MOD_SOURCES}
    vendor/minhook/src/buffer.c vendor/minhook/src/hook.c vendor/minhook/src/trampoline.c vendor/minhook/src/hde/hde64.c
    src/dinput8.def)
set_target_properties(dbhaccess PROPERTIES OUTPUT_NAME dinput8)
target_include_directories(dbhaccess PRIVATE src vendor/minhook/include vendor/miniaudio)
target_compile_options(dbhaccess PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/EHa>)
target_link_libraries(dbhaccess PRIVATE dbghelp bcrypt user32)
