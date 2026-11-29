# Runs right after project(Lithtech).

# Emscripten's toolchain turns SHARED libraries into static ones. The game modules must stay
# separate side modules (see web/spikes/emscripten-modules), so allow shared libraries again.
set_property(GLOBAL PROPERTY TARGET_SUPPORTS_SHARED_LIBS TRUE)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_SHARED_LIBRARY_SUFFIX ".so")
set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -sSIDE_MODULE=1 -Wl,-Bsymbolic")
set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -sMAIN_MODULE=1 -sALLOW_MEMORY_GROWTH=1 -sMAXIMUM_MEMORY=4GB")
add_compile_options(-fPIC -sUSE_SDL=2)

# pkg-config files for OpenAL (Emscripten's -lopenal) and the wasm build of mpg123.
if(NOT MPG123_PREFIX)
  message(FATAL_ERROR "Set MPG123_PREFIX to a wasm build of mpg123 (see web/spikes/mp3-decode).")
endif()
configure_file("${LITHTECH_WEB_DIR}/pkgconfig/openal.pc.in" "${CMAKE_BINARY_DIR}/pkgconfig/openal.pc" @ONLY)
configure_file("${LITHTECH_WEB_DIR}/pkgconfig/libmpg123.pc.in" "${CMAKE_BINARY_DIR}/pkgconfig/libmpg123.pc" @ONLY)
if(NOT DXVK_NATIVE_PREFIX)
  message(FATAL_ERROR "Set DXVK_NATIVE_PREFIX to the dxvk-native source tree (see web/scripts/container-build.sh).")
endif()
configure_file("${LITHTECH_WEB_DIR}/pkgconfig/dxvk-d3d9.pc.in" "${CMAKE_BINARY_DIR}/pkgconfig/dxvk-d3d9.pc" @ONLY)
set(ENV{PKG_CONFIG_PATH} "${CMAKE_BINARY_DIR}/pkgconfig")
set(ENV{PKG_CONFIG_LIBDIR} "${CMAKE_BINARY_DIR}/pkgconfig")
