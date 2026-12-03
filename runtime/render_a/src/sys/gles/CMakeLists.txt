project(LIB_D3D9GLES)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_package(SDL2 REQUIRED)

set(GEN_DIR ${CMAKE_CURRENT_BINARY_DIR}/gen)
set(GEN_HEADER ${GEN_DIR}/d3d9_unsupported.h)
add_custom_command(OUTPUT ${GEN_HEADER}
	COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/gen_d3d9_unsupported.py ${D3D9_HEADER} ${GEN_HEADER}
	DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/gen_d3d9_unsupported.py ${D3D9_HEADER}
	COMMENT "Generating the D3D9 unsupported-method base classes")

add_library(${PROJECT_NAME} STATIC
	${GEN_HEADER}
	d3d9_gles.cpp
	d3d9_gles_device.cpp
	d3d9_gles_ffp.cpp
	d3d9_gles_ps.cpp
	d3d9_gles_resources.cpp)

target_include_directories(${PROJECT_NAME} PRIVATE ${GEN_DIR} ${DXVK_INCLUDE_DIRS} ${GLES3_INCLUDE_DIR} ${SDL2_INCLUDE_DIRS})
target_compile_options(${PROJECT_NAME} PRIVATE -Wall -Werror)
target_link_libraries(${PROJECT_NAME} PUBLIC ${ANGLE_GLESV2_LIBRARY})
