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
  src/context_state.cpp
  src/disc_assets.cpp
  src/hud_mode.cpp
  src/map_baker.cpp
  src/tracker_data.cpp
  src/ui_context_views.cpp
  src/ui_hud_strip.cpp
  src/ui_map_tab.cpp
  src/ui_tracker_tab.cpp
  src/ui_deck_tab.cpp
  src/input_gestures.cpp
  src/renderer_gl.cpp
  port_hooks/file_select_export.cpp
)

target_include_directories(eclipse_ds_companion
  PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
  PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/port_hooks
)

target_compile_features(eclipse_ds_companion PUBLIC cxx_std_17)
set_target_properties(eclipse_ds_companion PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(ANDROID)
  target_compile_definitions(eclipse_ds_companion PRIVATE ECLIPSE_DS_GLES=1)
endif()

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(eclipse_ds_companion PRIVATE -Wall -Wextra)
endif()
