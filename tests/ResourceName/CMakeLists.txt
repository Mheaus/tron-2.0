project(Test_ResourceName)

include_directories(${CMAKE_SOURCE_DIR}/engine/runtime/shared/src)

add_executable(${PROJECT_NAME} main.cpp)
set_target_properties(${PROJECT_NAME}
	PROPERTIES OUTPUT_NAME testResourceName)
