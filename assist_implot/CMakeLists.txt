cmake_minimum_required(VERSION 3.10)
project(assist_implot)

set(CMAKE_CXX_STANDARD 17)

include_directories(src/)

file(GLOB_RECURSE HEADER_FILES
    "src/*.h"
    "src/*.inl"
)

file(GLOB_RECURSE SOURCE_FILES
    "src/*.cpp"
)

find_package(assist_core REQUIRED)
find_package(assist_imgui REQUIRED)
find_package(implot REQUIRED)

add_library(${PROJECT_NAME} SHARED ${SOURCE_FILES} ${HEADER_FILES})
           
target_link_libraries(${PROJECT_NAME} 
                      assist_core
                      assist_imgui
                      implot
)

assist_create_plugin(${PROJECT_NAME}
    description [[Statistics and profiling: configuration, timeline, diagrams and tables.]]
    gui [[ShowStats|Stats]]
    persistence [[silent]]
    auto-load [[
assist_imgui
]])
            
