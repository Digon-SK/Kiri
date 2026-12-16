cmake_minimum_required(VERSION 3.25)
# PDB embebido (/Z7): evita problemas de mspdbsrv con compilacion paralela
set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>" CACHE STRING "")
project(Kiri VERSION 0.1.0 LANGUAGES C CXX)

# ---------------------------------------------------------------------------
#  Kiri - juego de accion y aventura en mundo abierto (Japon, 1868) sobre Angelical Engine.
#  El motor es el submodulo angelical/ (repositorio privado).
# ---------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO ${CMAKE_BINARY_DIR}/bin)

if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/angelical/CMakeLists.txt)
    message(FATAL_ERROR "Falta el motor (Angelical Engine) en angelical/. Es un submodulo privado: "
                        "git submodule update --init (necesitas acceso al repositorio del motor).")
endif()
add_subdirectory(angelical)
add_subdirectory(game)
