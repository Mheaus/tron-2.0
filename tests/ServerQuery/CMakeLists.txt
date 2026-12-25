project(Test_ServerQuery)

include_directories(${CMAKE_SOURCE_DIR}/game/shared)

add_executable(${PROJECT_NAME} main.cpp ${CMAKE_SOURCE_DIR}/game/shared/ServerQueryProtocol.cpp)
set_target_properties(${PROJECT_NAME}
	PROPERTIES OUTPUT_NAME testServerQuery)
