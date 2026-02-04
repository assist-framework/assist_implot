cmake_minimum_required(VERSION 3.5)
project(implot)

set(CMAKE_CXX_STANDARD 17)
add_compile_options(-Wall -Wextra -Wpedantic)
add_compile_definitions( IMGUI_DEFINE_MATH_OPERATORS )
add_definitions(-w)

include_directories(implot/)

list(APPEND IMGUI_HEADER_FILES
    implot/implot_internal.h
    implot/implot.h
)


list(APPEND IMGUI_SOURCE_FILES
    implot/implot.cpp
    implot/implot_items.cpp
    src/initPlugin.cpp
)

find_package(imgui REQUIRED)

add_library(${PROJECT_NAME} SHARED ${IMGUI_SOURCE_FILES} ${IMGUI_HEADER_FILES})
target_link_libraries(${PROJECT_NAME} imgui)
