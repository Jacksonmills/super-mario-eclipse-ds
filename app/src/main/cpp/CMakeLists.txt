cmake_minimum_required(VERSION 3.20)
project(eclipse_ds_android C CXX)

set(SMS_PORT_ROOT "" CACHE PATH "Path to staged sms-port CMake root")
set(ECLIPSE_DS_COMPANION_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../../companion" CACHE PATH "Path to shared companion library")

if(NOT SMS_PORT_ROOT OR NOT EXISTS "${SMS_PORT_ROOT}/CMakeLists.txt")
  message(FATAL_ERROR "SMS_PORT_ROOT must point to a valid sms-port directory (got '${SMS_PORT_ROOT}')")
endif()

# Build the shared C++ companion library + Android EGL 3.1 Presentation JNI
# bridge as a single SHARED library (libeclipse_ds_companion.so) so both
# GameActivity/CompanionPresentation (JNI) and libsms.so (game-thread state
# export) bind to the exact same CompanionBridge and DiscAssetStore singletons
# without increasing libsms.so's low-32-bit compatibility PT_LOAD span.
set(ECLIPSE_DS_COMPANION_SHARED ON CACHE BOOL "" FORCE)
add_subdirectory("${ECLIPSE_DS_COMPANION_DIR}" "${CMAKE_BINARY_DIR}/eclipse_ds_companion")

target_sources(eclipse_ds_companion PRIVATE
  "${CMAKE_CURRENT_LIST_DIR}/android_companion_egl.cpp"
)
target_link_libraries(eclipse_ds_companion PRIVATE
  EGL
  GLESv3
  android
  log
  ${CMAKE_DL_LIBS}
)
target_link_options(eclipse_ds_companion PRIVATE
  -Wl,-z,max-page-size=16384
)

# Build the staged sms-port targets (sms, smsbootstrap, SDL2, sms_abi_check, gx_selftest).
add_subdirectory("${SMS_PORT_ROOT}" "${CMAKE_BINARY_DIR}/sms_port")

if(TARGET gx_selftest)
  target_link_libraries(gx_selftest PRIVATE eclipse_ds_companion)
endif()
