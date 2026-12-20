cmake_minimum_required(VERSION 3.16)
project(eclipse_ds_companion CXX)

option(ECLIPSE_DS_COMPANION_SHARED "Build companion library as a shared library (Android)" OFF)

set(_companion_lib_type STATIC)
if(ECLIPSE_DS_COMPANION_SHARED)
  set(_companion_lib_type SHARED)
endif()

add_library(eclipse_ds_companion ${_companion_lib_type}
  src/bridge.cpp
  src/bridge_c.cpp
  src/disc_assets.cpp
  src/ui_hud_strip.cpp
  src/renderer_gl.cpp
)

target_include_directories(eclipse_ds_companion
  PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_features(eclipse_ds_companion PUBLIC cxx_std_17)
set_target_properties(eclipse_ds_companion PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(ANDROID)
  target_compile_definitions(eclipse_ds_companion PRIVATE ECLIPSE_DS_GLES=1)
endif()

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(eclipse_ds_companion PRIVATE -Wall -Wextra)
endif()
