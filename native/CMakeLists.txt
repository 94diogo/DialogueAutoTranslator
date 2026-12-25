cmake_minimum_required(VERSION 3.21)

# Teste de viabilidade (Fase 1). Não é o mod final.
project(DialogueAutoTranslator VERSION 0.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

# CommonLibSSE-NG (alandtse, tag v16.12.0): submódulo em native/extern.
# SE + AE em uma DLL, sem VR.
set(COMMONLIB_DIR "${CMAKE_CURRENT_SOURCE_DIR}/extern/CommonLibSSE-NG")
set(ENABLE_SKYRIM_SE ON CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_AE ON CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_VR OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(SKSE_SUPPORT_PATCH_SAFETY OFF CACHE BOOL "" FORCE)
set(COMMONLIB_PREBUILT OFF CACHE BOOL "" FORCE)
set(COMMONLIB_ENABLE_IPO OFF CACHE BOOL "" FORCE)
add_subdirectory(${COMMONLIB_DIR} ${CMAKE_BINARY_DIR}/commonlib EXCLUDE_FROM_ALL)
include(${COMMONLIB_DIR}/cmake/CommonLibSSE.cmake)

find_package(spdlog CONFIG REQUIRED)

add_commonlibsse_plugin(DialogueAutoTranslator
    AUTHOR "SirTanejo"
    USE_ADDRESS_LIBRARY
    SOURCES
        src/main.cpp
        src/Engine.cpp
        src/LineTranslator.cpp
        src/LanguageGate.cpp
        src/PostEdit.cpp)

target_include_directories(DialogueAutoTranslator PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(DialogueAutoTranslator PRIVATE spdlog::spdlog)
target_precompile_headers(DialogueAutoTranslator PRIVATE src/PCH.h)
target_compile_definitions(DialogueAutoTranslator PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)

# Idioma de destino do pacote: cmake ... -DDAT_TARGET_LANG=es (pt, es, it, ru, ja, zh, ko, en, pl).
set(DAT_TARGET_LANG "pt" CACHE STRING "Idioma de destino do pacote")
target_compile_definitions(DialogueAutoTranslator PRIVATE DAT_TARGET_LANG=\"${DAT_TARGET_LANG}\")
target_compile_options(DialogueAutoTranslator PRIVATE /W4 /permissive- /Zc:preprocessor /utf-8)
