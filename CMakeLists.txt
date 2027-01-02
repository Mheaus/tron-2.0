cmake_minimum_required(VERSION 3.16)
# The oldest macOS of the build: -DCMAKE_OSX_DEPLOYMENT_TARGET, else MACOSX_DEPLOYMENT_TARGET, else 15.0.
# It must be set before project(). The FFmpeg build of cmake/macos-deps.cmake uses it too.
if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
	if(DEFINED ENV{MACOSX_DEPLOYMENT_TARGET})
		set(_osx_min "$ENV{MACOSX_DEPLOYMENT_TARGET}")
	else()
		set(_osx_min "15.0")
	endif()
	set(CMAKE_OSX_DEPLOYMENT_TARGET "${_osx_min}" CACHE STRING "The oldest macOS of the build" FORCE)
endif()
project(Lithtech)

foreach(submodule json cppcodec)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${submodule}/CMakeLists.txt")
        message(FATAL_ERROR "The git submodule '${submodule}' is empty. Run: git submodule update --init --recursive")
    endif()
endforeach()


if(APPLE)
  # The D3D9 renderer runs on the in-tree GL ES 3 shim (platform/gles) over ANGLE.
  find_package(PkgConfig)
  include(${CMAKE_SOURCE_DIR}/cmake/macos-deps.cmake)
  set(GL OFF)
  set(VK ON)
elseif(NOT WIN32)
  find_package(PkgConfig)
  pkg_check_modules(DXVK dxvk-d3d9)
  if(DXVK_FOUND)
    set(GL OFF)
    set(VK ON)
  else()
    set(GL ON)
    set(VK OFF)
  endif()
endif()

option(BUILD_ENGINE "Build engine" ON)
if(WIN32)
option(ENABLE_D3D "Enable Direct3D" ON)
option(ENABLE_DIRECTX "Enable DirectX" ON)
option(ENABLE_DIRECTSHOW "Enable DirectShow" ON)
option(ENABLE_OPENAL "Use OpenAL as audio backend" OFF)
option(ENABLE_DIRECTMUSIC "Use DirectMusic as music backend" ON)
else(WIN32)
option(ENABLE_OPENGL "Enable OpenGL 3.3" ${GL})
option(ENABLE_VULKAN "Enable Vulkan" OFF)
option(ENABLE_DXVK "Enable DXVK" ${VK})
option(ENABLE_OPENAL "Use OpenAL as audio backend" ON)
option(ENABLE_DIRECTMUSIC OFF)
endif(WIN32)
option(ENABLE_NULL_RENDER "Link the null renderer instead of the Direct3D renderer" OFF)
option(USE_INTERNAL_ZLIB "Use bundled zlib" ON)			# eventually want default to be OFF
option(USE_INTERNAL_FREETYPE "Use bundled freetype" ON)	# eventually want default to be OFF

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/OUT")
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED 17)

# The build generates sources with Node.js scripts (the string table of CRes, the D3D9 shim base classes).
find_program(NODE_EXECUTABLE NAMES node nodejs NO_CMAKE_FIND_ROOT_PATH)
if(NOT NODE_EXECUTABLE)
    message(FATAL_ERROR "Node.js not found: the build needs node to generate sources")
endif()

# The code assumes a signed char, as on x86. arm64 makes char unsigned by default.
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-fsigned-char)
    # __FILE__ and the debug info get paths relative to the source or build folder.
    # The binaries must not hold the absolute path of the build machine. The build map comes last
    # because the build folder can be inside the source folder.
    add_compile_options("-ffile-prefix-map=${CMAKE_SOURCE_DIR}/=" "-ffile-prefix-map=${CMAKE_BINARY_DIR}/=")
endif()

if(APPLE)
    # The macOS SDK marks sprintf and vsprintf deprecated. The code uses them in many places.
    add_compile_options(-Wno-deprecated-declarations)
    # The game modules use engine symbols that the executable exports, as on Linux.
    # Mach-O needs this flag to leave them unresolved at link time.
    set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -undefined dynamic_lookup")
    set(CMAKE_MODULE_LINKER_FLAGS "${CMAKE_MODULE_LINKER_FLAGS} -undefined dynamic_lookup")
    # The engine loads the game modules by their Linux names (libCShell.so, libCRes.so).
    set(CMAKE_SHARED_LIBRARY_SUFFIX ".so")
endif()

if (ENABLE_DXVK)
	option(ENABLE_D3D "Enable Direct3D" ON)
	if(APPLE)
		add_definitions(-DLT_D3D9_GLES)
	elseif(EMSCRIPTEN)
		if(NOT ENABLE_NULL_RENDER)
			add_definitions(-DLT_D3D9_GLES)
		endif()
	else()
		pkg_check_modules(DXVK dxvk-d3d9)
	endif()
	add_definitions(-DUSE_DXVK)
endif()

if (ENABLE_OPENAL AND NOT WIN32)
	pkg_check_modules(OPENAL REQUIRED openal)
	pkg_check_modules(MPG123 REQUIRED libmpg123)
endif()

if(ENABLE_D3D)
    add_definitions(-D__D3D -D__D3DREND)
endif(ENABLE_D3D)

# Startup movies: FFmpeg with the Bink decoders only, from docker/linux/ffmpeg-bink.sh.
# Without it, the game logs a line and goes to the menu.
if(ENABLE_DXVK)
	set(FFMPEG_BINK_PREFIX "/opt/ffmpeg-bink" CACHE PATH "Install folder of the FFmpeg Bink build")
	find_path(FFMPEG_BINK_INCLUDE_DIR libavformat/avformat.h PATHS "${FFMPEG_BINK_PREFIX}/include" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
	set(FFMPEG_BINK_LIBRARIES)
	if(EMSCRIPTEN)
		# One side module (ffmpeg-bink.sh --wasm): the page loads it as a separate, replaceable file.
		set(_ffmpeg_libs ffmpeg-bink)
	else()
		set(_ffmpeg_libs avformat avcodec avutil)
	endif()
	set(_ffmpeg_found ON)
	foreach(_lib ${_ffmpeg_libs})
		find_library(FFMPEG_BINK_${_lib} NAMES ${_lib} lib${_lib}.so PATHS "${FFMPEG_BINK_PREFIX}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
		list(APPEND FFMPEG_BINK_LIBRARIES ${FFMPEG_BINK_${_lib}})
		if(NOT FFMPEG_BINK_${_lib})
			set(_ffmpeg_found OFF)
		endif()
	endforeach()
	if(FFMPEG_BINK_INCLUDE_DIR AND _ffmpeg_found)
		set(LT_VIDEO_FFMPEG ON)
		message(STATUS "Movies: FFmpeg from ${FFMPEG_BINK_PREFIX}")
	else()
		message(STATUS "Movies: no FFmpeg in ${FFMPEG_BINK_PREFIX}, the game does not play them")
	endif()
endif()


if(WIN32)
    add_definitions(-D_WINDOWS)
else(WIN32)
    add_definitions(-D_LINUX -D__LINUX)
    # stat and readdir must read 64-bit inodes and sizes on a 32-bit build too.
    # Without this, glibc returns EOVERFLOW for a file with a 64-bit inode.
    add_definitions(-D_FILE_OFFSET_BITS=64)
    set(LINUX 1)
endif(WIN32)

if(MSVC)
    add_definitions(-D_CRT_SECURE_NO_WARNINGS -D_CRT_NONSTDC_NO_DEPRECATE)
endif(MSVC)

if(DEBUG)
    add_definitions(-D_DEBUG)
else(DEBUG)
    add_definitions(-D_FINAL)
endif(DEBUG)


if(USE_INTERNAL_ZLIB)
    #set zlib vars
    add_subdirectory(engine/libs/zlib)							# LIB_ZLib
else(USE_INTERNAL_ZLIB)
    find_package(ZLIB)
endif(USE_INTERNAL_ZLIB)

# move to Lib_UI CMakeLists.txt?
if(USE_INTERNAL_FREETYPE)
    #set freetype vars
else(USE_INTERNAL_FREETYPE)
    find_package(Freetype)
endif(USE_INTERNAL_FREETYPE)


add_subdirectory(engine/libs/lith)								# LIB_Lith
add_subdirectory(engine/libs/stdlith)							# LIB_StdLith
add_subdirectory(engine/libs/ltmem)							# LIB_LTMem
add_subdirectory(engine/libs/rezmgr)							# LIB_RezMgr
add_subdirectory(engine/libs/RandomGen)                        # LIB_Random

if(LINUX)
    set(JSON_BuildTests off)
    add_subdirectory(engine/libs/DynRes)
    add_subdirectory(json)
endif(LINUX)

if(BUILD_ENGINE)
    add_subdirectory(engine/runtime/ui)						# LIB_UI
    add_subdirectory(engine/runtime/info)						# LIB_Info
    add_subdirectory(engine/runtime/sound)						# LIB_ILTSound
    add_subdirectory(engine/runtime/server)					# DLL_Server
    add_subdirectory(engine/runtime/client)					# EXE_Lithtech

	if(ENABLE_D3D AND NOT ENABLE_NULL_RENDER)
		add_subdirectory(engine/runtime/render_a/src/sys/d3d)	# LIB_D3DRender
		if(APPLE OR EMSCRIPTEN)
			add_subdirectory(platform/gles)	# LIB_D3D9GLES
		endif()
	endif()
	 if(WIN32)
        if(NOT ENABLE_OPENAL)
            add_subdirectory(engine/runtime/sound/src/sys/s_dx8)	# DLL_SndDrvDX8
        endif(NOT ENABLE_OPENAL)

        if(ENABLE_DIRECTSHOW)
            add_subdirectory(engine/libs/dshow)					# LIB_DShow
        endif(ENABLE_DIRECTSHOW)

        add_subdirectory(engine/runtime/winbuild/ltmsg)		# DLL_LTMsg
    endif(WIN32)
endif(BUILD_ENGINE)

# Tron 2.0 game code. It lives in game/.
# TronVersionMgr.cpp logs the commit of the build and writes it next to each save.
set(TRON_GIT_COMMIT_DIR "${CMAKE_BINARY_DIR}/generated/TronGitCommit")
add_custom_target(TronGitCommit
    COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR} -DOUTPUT=${TRON_GIT_COMMIT_DIR}/TronGitCommit.h
        -P ${CMAKE_SOURCE_DIR}/cmake/TronGitCommit.cmake
    BYPRODUCTS ${TRON_GIT_COMMIT_DIR}/TronGitCommit.h
    VERBATIM)
add_subdirectory(engine/libs/MFCStub)
add_subdirectory(engine/libs/ButeMgr)
add_subdirectory(engine/libs/CryptMgr)
add_subdirectory(engine/libs/RegMgr)
add_subdirectory(engine/libs/LTGUIMgr)
if(EMSCRIPTEN)
    add_subdirectory(platform/web/stubs/ServerDir)
elseif(APPLE)
    add_subdirectory(engine/libs/ServerDir/stub)
else()
    add_subdirectory(engine/libs/ServerDir)
    add_subdirectory(engine/libs/WONAPI)
endif()
add_subdirectory(game/clientfx)		# ClientFXDLL
add_subdirectory(game/res/client)		# ClientRes
add_subdirectory(game/client)	# ClientShellDLL
add_subdirectory(game/server)		# ObjectDLL
add_subdirectory(game/res/server)		# ServerRes

if(NOT WIN32 AND NOT APPLE AND NOT EMSCRIPTEN)
add_subdirectory(tests/RegMgr)
add_subdirectory(tests/CShell)
add_subdirectory(tests/DynRes)
add_subdirectory(tests/DynResDLL)
add_subdirectory(tests/rndgen)
add_subdirectory(tests/ServerQuery)
add_subdirectory(tests/ClientMsgRules)
add_subdirectory(tests/LightCycleTrail)
add_subdirectory(tests/ResourceName)
endif()
