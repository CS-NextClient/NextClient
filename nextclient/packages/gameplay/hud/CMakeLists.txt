cmake_minimum_required(VERSION 3.21)
project(hud)

set(CMAKE_CXX_STANDARD 23)

add_library(${PROJECT_NAME} STATIC
        src/hud_color.cpp
)
add_library(hud::hud ALIAS ${PROJECT_NAME})

set_target_properties(${PROJECT_NAME} PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(${PROJECT_NAME} PUBLIC include)
target_link_libraries(${PROJECT_NAME} PUBLIC cvars::cvars goldsrc::abi ncl_math::ncl_math)
