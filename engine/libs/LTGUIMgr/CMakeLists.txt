project(LIB_LTGUIMgr)

find_package(SDL2 REQUIRED)

add_library(${PROJECT_NAME} STATIC
	ltguibutton.cpp
	ltguicolumnctrl.cpp
	ltguicommandhandler.cpp
	ltguictrl.cpp
	ltguicyclectrl.cpp
	ltguieditctrl.cpp
	ltguiframe.cpp
	ltguilargetext.cpp
	ltguilistctrl.cpp
	ltguislider.cpp
	ltguitextitemctrl.cpp
	ltguitoggle.cpp
	ltguiwindow.cpp)

add_definitions(-D_LITHTECH2 -DLT15_COMPAT)

include_directories(../../sdk/inc ${SDL2_INCLUDE_DIRS})

if(LINUX)
    set_target_properties(${PROJECT_NAME} PROPERTIES COMPILE_FLAGS "-fPIC")
endif(LINUX)
