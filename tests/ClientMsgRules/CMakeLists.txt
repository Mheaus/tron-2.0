project(Test_ClientMsgRules)

include_directories(${CMAKE_SOURCE_DIR}/game/shared)

add_executable(${PROJECT_NAME} main.cpp)
set_target_properties(${PROJECT_NAME}
	PROPERTIES OUTPUT_NAME testClientMsgRules)
