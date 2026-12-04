project(Test_CShell)
cmake_minimum_required(VERSION 3.16)

include(FindPkgConfig)
find_package(SDL2 REQUIRED)

set(exec_src
    src/shell.cpp)

set(libs
	${SDL2_LIBRARIES}
	LIB_Lith)

include_directories(../../engine/sdk/inc
	${SDL2_INCLUDE_DIRS}
	../../engine/libs/MFCStub
	../../engine/libs/stdlith
	../../engine/libs/ButeMgr
	../../engine/libs/CryptMgr
	../../engine/libs/lith
	../../engine/libs/RegMgr
	../../engine/libs/LTGUIMgr
	../../engine/libs/ServerDir
)

add_library(${PROJECT_NAME} SHARED ${exec_src})

set_target_properties(${PROJECT_NAME}
        PROPERTIES OUTPUT_NAME CShell)

target_link_libraries(${PROJECT_NAME} ${libs})

