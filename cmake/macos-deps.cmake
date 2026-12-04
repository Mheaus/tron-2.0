# Pinned third-party files for the native macOS build. Each download is checked by SHA-256.
#
#  - Direct3D 9 headers from dxvk-native native-1.9.2b (zlib licence). The macOS build
#    uses the headers only: the D3D9 device is the in-tree GL ES 3 shim.
#  - Khronos GL ES 3 and KHR headers, at fixed commits of the Khronos registries.
#  - ANGLE (libEGL.dylib, libGLESv2.dylib, BSD licence) from the Electron v43.8.12
#    darwin-arm64 release (2026-11-19). ANGLE uses its Metal back end on macOS.

set(LT_DEPS_DIR "${CMAKE_BINARY_DIR}/_deps" CACHE PATH "Download and extract folder for the macOS dependencies")

function(lt_fetch url file sha256)
  if(NOT EXISTS "${file}")
    message(STATUS "Downloading ${url}")
    file(DOWNLOAD "${url}" "${file}.part" EXPECTED_HASH SHA256=${sha256} STATUS st TLS_VERIFY ON)
    list(GET st 0 code)
    if(NOT code EQUAL 0)
      file(REMOVE "${file}.part")
      message(FATAL_ERROR "Download failed: ${url}: ${st}")
    endif()
    file(RENAME "${file}.part" "${file}")
  endif()
endfunction()

# dxvk-native headers
set(_dxvk_tgz "${LT_DEPS_DIR}/dxvk-native-1.9.2b.tar.gz")
lt_fetch("https://github.com/Joshua-Ashton/dxvk-native/archive/refs/tags/native-1.9.2b.tar.gz"
  "${_dxvk_tgz}" cc8779310632793f8ef3e9111584bcf3260d82f447ebed83dee91acf5af7ae71)
set(_dxvk_dir "${LT_DEPS_DIR}/dxvk-native")
if(NOT EXISTS "${_dxvk_dir}/include/native/directx/d3d9.h")
  file(ARCHIVE_EXTRACT INPUT "${_dxvk_tgz}" DESTINATION "${LT_DEPS_DIR}/dxvk-extract"
    PATTERNS "dxvk-native-native-1.9.2b/include/native")
  file(RENAME "${LT_DEPS_DIR}/dxvk-extract/dxvk-native-native-1.9.2b" "${_dxvk_dir}")
  file(REMOVE_RECURSE "${LT_DEPS_DIR}/dxvk-extract")
endif()
set(DXVK_INCLUDE_DIRS
  "${_dxvk_dir}/include/native/directx"
  "${_dxvk_dir}/include/native/windows"
  "${_dxvk_dir}/include/native/wsi"
  "${_dxvk_dir}/include/native")
set(D3D9_HEADER "${_dxvk_dir}/include/native/directx/d3d9.h")

# Khronos headers
set(_khr "${LT_DEPS_DIR}/khronos")
set(_gl_reg "https://raw.githubusercontent.com/KhronosGroup/OpenGL-Registry/6af574a14089ccfee87efe230ebcdd8742859813/api")
set(_egl_reg "https://raw.githubusercontent.com/KhronosGroup/EGL-Registry/00de6df1cc738a7a9e138680273363cde5345123/api")
lt_fetch("${_gl_reg}/GLES3/gl3.h" "${_khr}/GLES3/gl3.h" a0e4880142bd059bd4d7446f257920b5020b8bbb0a86eb0149cbd1ea2fcf8cb0)
lt_fetch("${_gl_reg}/GLES3/gl3platform.h" "${_khr}/GLES3/gl3platform.h" a9e060dae5a2b11c5a889b679692b7089a10a7e03ebfbb6cf28217f6e322fb08)
lt_fetch("${_gl_reg}/GLES2/gl2ext.h" "${_khr}/GLES2/gl2ext.h" 9afc725e9dda7c8b476e7337e75b22fa660ed462c169e203ec28c10e62f91f4c)
lt_fetch("${_egl_reg}/KHR/khrplatform.h" "${_khr}/KHR/khrplatform.h" 7b1e01aaa7ad8f6fc34b5c7bdf79ebf5189bb09e2c4d2e79fc5d350623d11e83)
set(GLES3_INCLUDE_DIR "${_khr}")

# ANGLE
set(_electron_zip "${LT_DEPS_DIR}/electron-v43.8.12-darwin-arm64.zip")
lt_fetch("https://github.com/electron/electron/releases/download/v43.8.12/electron-v43.8.12-darwin-arm64.zip"
  "${_electron_zip}" d48d1b50bb4afa3e96991c350cff5ef0d493731456b13c003bc4f354f5909dcb)
set(ANGLE_DIR "${LT_DEPS_DIR}/angle")
if(NOT EXISTS "${ANGLE_DIR}/libGLESv2.dylib")
  set(_lib "Electron.app/Contents/Frameworks/Electron Framework.framework/Versions/A/Libraries")
  file(ARCHIVE_EXTRACT INPUT "${_electron_zip}" DESTINATION "${LT_DEPS_DIR}/electron-extract"
    PATTERNS "${_lib}/libEGL.dylib" "${_lib}/libGLESv2.dylib")
  file(MAKE_DIRECTORY "${ANGLE_DIR}")
  foreach(_f libEGL.dylib libGLESv2.dylib)
    file(RENAME "${LT_DEPS_DIR}/electron-extract/${_lib}/${_f}" "${ANGLE_DIR}/${_f}")
  endforeach()
  file(REMOVE_RECURSE "${LT_DEPS_DIR}/electron-extract")
endif()
file(SHA256 "${ANGLE_DIR}/libEGL.dylib" _h)
if(NOT _h STREQUAL "7805f080f19f82a6e626d0418589eebb683a8d25534c89057bccd518609e330a")
  message(FATAL_ERROR "Unexpected libEGL.dylib checksum ${_h}")
endif()
file(SHA256 "${ANGLE_DIR}/libGLESv2.dylib" _h)
if(NOT _h STREQUAL "697218765397c364839e915666166c3945a2e00e6eb4e6b8295b4fd94531635f")
  message(FATAL_ERROR "Unexpected libGLESv2.dylib checksum ${_h}")
endif()

# The Electron dylibs have the install name ./libX.dylib, which dyld resolves from the current
# folder. Copy them next to the executable with an @rpath install name, then sign them again:
# arm64 macOS refuses a library whose signature does not match.
set(_angle_out "${CMAKE_BINARY_DIR}/OUT")
foreach(_f libEGL.dylib libGLESv2.dylib)
  if(NOT EXISTS "${_angle_out}/${_f}" OR "${ANGLE_DIR}/${_f}" IS_NEWER_THAN "${_angle_out}/${_f}")
    file(COPY "${ANGLE_DIR}/${_f}" DESTINATION "${_angle_out}")
    execute_process(COMMAND install_name_tool -id "@rpath/${_f}" "${_angle_out}/${_f}" RESULT_VARIABLE _r ERROR_QUIET)
    if(NOT _r EQUAL 0)
      message(FATAL_ERROR "install_name_tool failed on ${_f}")
    endif()
    execute_process(COMMAND codesign --force --sign - "${_angle_out}/${_f}" RESULT_VARIABLE _r ERROR_QUIET)
    if(NOT _r EQUAL 0)
      message(FATAL_ERROR "codesign failed on ${_f}")
    endif()
  endif()
endforeach()
set(ANGLE_GLESV2_LIBRARY "${_angle_out}/libGLESv2.dylib")

# FFmpeg with the Bink decoders only (LGPL 2.1 or later, shared libraries), for the startup movies.
# docker/linux/ffmpeg-bink.sh downloads the pinned release, checks it and builds it.
# The libraries keep the configure line, so FFmpeg is configured with the neutral prefix of the
# Linux image and installed with a DESTDIR. The stamp file marks an install of this kind:
# without it, CMake builds FFmpeg again. A second stamp holds the oldest macOS of the build:
# FFmpeg builds again when CMAKE_OSX_DEPLOYMENT_TARGET changes.
set(FFMPEG_BINK_PREFIX "${LT_DEPS_DIR}/ffmpeg-bink" CACHE PATH "Install folder of the FFmpeg Bink build")
set(_ffmpeg_configure_prefix "/opt/ffmpeg-bink")
set(_ffmpeg_stamp "${FFMPEG_BINK_PREFIX}/share/ffmpeg/configure-prefix")
set(_ffmpeg_min_stamp "${FFMPEG_BINK_PREFIX}/share/ffmpeg/macos-min")
set(_ffmpeg_min "")
if(EXISTS "${_ffmpeg_min_stamp}")
  file(STRINGS "${_ffmpeg_min_stamp}" _ffmpeg_min LIMIT_COUNT 1)
endif()
if(NOT EXISTS "${FFMPEG_BINK_PREFIX}/lib/libavformat.dylib" OR NOT EXISTS "${_ffmpeg_stamp}"
    OR NOT _ffmpeg_min STREQUAL CMAKE_OSX_DEPLOYMENT_TARGET)
  message(STATUS "Building FFmpeg (Bink decoders only) for macOS ${CMAKE_OSX_DEPLOYMENT_TARGET} in ${FFMPEG_BINK_PREFIX}")
  string(FIND "${FFMPEG_BINK_PREFIX}/" "${LT_DEPS_DIR}/" _in_deps)
  if(EXISTS "${FFMPEG_BINK_PREFIX}" AND NOT _in_deps EQUAL 0)
    message(FATAL_ERROR "${FFMPEG_BINK_PREFIX} has no ${_ffmpeg_stamp}: remove the folder or build FFmpeg there with docker/linux/ffmpeg-bink.sh")
  endif()
  set(_ffmpeg_destdir "${LT_DEPS_DIR}/ffmpeg-bink-destdir")
  file(REMOVE_RECURSE "${_ffmpeg_destdir}" "${FFMPEG_BINK_PREFIX}")
  execute_process(COMMAND ${CMAKE_COMMAND} -E env "FFMPEG_BINK_DESTDIR=${_ffmpeg_destdir}"
      "MACOSX_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET}"
      bash "${CMAKE_SOURCE_DIR}/docker/linux/ffmpeg-bink.sh" "${_ffmpeg_configure_prefix}" "${LT_DEPS_DIR}/ffmpeg-bink-build"
    RESULT_VARIABLE _r OUTPUT_FILE "${LT_DEPS_DIR}/ffmpeg-bink-build.log" ERROR_FILE "${LT_DEPS_DIR}/ffmpeg-bink-build.log")
  if(NOT _r EQUAL 0)
    message(FATAL_ERROR "FFmpeg build failed, see ${LT_DEPS_DIR}/ffmpeg-bink-build.log")
  endif()
  file(RENAME "${_ffmpeg_destdir}${_ffmpeg_configure_prefix}" "${FFMPEG_BINK_PREFIX}")
  file(REMOVE_RECURSE "${_ffmpeg_destdir}")
  file(WRITE "${_ffmpeg_stamp}" "${_ffmpeg_configure_prefix}\n")
  file(WRITE "${_ffmpeg_min_stamp}" "${CMAKE_OSX_DEPLOYMENT_TARGET}\n")
endif()
# The dylibs have the install name @rpath/libX.N.dylib. Lithtech finds them next to itself.
file(GLOB _ffmpeg_dylibs "${FFMPEG_BINK_PREFIX}/lib/libav*.[0-9]*.dylib")
foreach(_f ${_ffmpeg_dylibs})
  get_filename_component(_n "${_f}" NAME)
  if(_n MATCHES "^libav[a-z]+\\.[0-9]+\\.dylib$")
    configure_file("${_f}" "${_angle_out}/${_n}" COPYONLY)
  endif()
endforeach()
