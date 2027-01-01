project(Test_LightCycleTrail)

include_directories(${CMAKE_CURRENT_SOURCE_DIR}
	${CMAKE_SOURCE_DIR}/game/shared
	${CMAKE_SOURCE_DIR}/engine/sdk/inc)

add_executable(${PROJECT_NAME} main.cpp ${CMAKE_SOURCE_DIR}/game/shared/LightCycleTrail.cpp)
set_target_properties(${PROJECT_NAME}
	PROPERTIES OUTPUT_NAME testLightCycleTrail)
