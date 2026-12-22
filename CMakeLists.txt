cmake_minimum_required(VERSION 3.21)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
project(AIDecorator VERSION 0.1.0)

add_library(${PROJECT_NAME} SHARED src/main.cpp src/Ui.cpp src/Providers.cpp src/Editor.cpp)

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "GEODE_SDK is not set")
endif()
add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)
setup_geode_mod(${PROJECT_NAME})
target_link_libraries(${PROJECT_NAME} crypt32)
