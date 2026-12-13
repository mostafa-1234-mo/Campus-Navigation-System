cmake_minimum_required(VERSION 3.16)
project(CampusNavigation LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)

add_executable(CampusNavigation WIN32
    main.cpp
    CampusGraph.h CampusGraph.cpp
    CampusCanvas.h CampusCanvas.cpp
    MainWindow.h MainWindow.cpp
    Widgets.h Widgets.cpp
    Theme.h
    resources.qrc)

target_link_libraries(CampusNavigation PRIVATE Qt6::Widgets)

# fallback copy beside the executable, used if the resource is not compiled in
add_custom_command(TARGET CampusNavigation POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_CURRENT_SOURCE_DIR}/resources/campus.png
            $<TARGET_FILE_DIR:CampusNavigation>/campus.png)

if(MSVC)
    target_compile_options(CampusNavigation PRIVATE /utf-8)
endif()
