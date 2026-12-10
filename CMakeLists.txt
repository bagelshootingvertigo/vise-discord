cmake_minimum_required(VERSION 3.24)
project(ViseDiscord LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "vise-discord talks to Discord over a Windows named pipe; build it on Windows.")
endif()

# Vendored VISE SDK headers (third_party/vise-sdk, MIT). Point elsewhere for a newer SDK.
set(VISE_SDK_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/vise-sdk/include" CACHE PATH "VISE sdk/include")

add_library(vise_discord MODULE
    src/plugin.cpp
    src/config.cpp
    src/discord_ipc.cpp
)
target_include_directories(vise_discord PRIVATE "${VISE_SDK_INCLUDE_DIR}")
target_compile_features(vise_discord PRIVATE cxx_std_20)
target_link_libraries(vise_discord PRIVATE user32)
set_target_properties(vise_discord PROPERTIES
    OUTPUT_NAME "vise-discord"
    PREFIX ""
    SUFFIX ".asi"
    CXX_EXTENSIONS OFF
    MSVC_RUNTIME_LIBRARY "MultiThreaded"   # static CRT: no VC++ redistributable needed
)
if(MSVC)
    target_compile_options(vise_discord PRIVATE /W4 /permissive- /utf-8 /EHsc)
endif()
