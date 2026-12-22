cmake_minimum_required(VERSION 3.22)

project(server_rpi)
enable_language(C CXX)
message("Build type: " ${CMAKE_BUILD_TYPE})

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)

include(${CMAKE_CURRENT_SOURCE_DIR}/libs/fast_tcp/fast_tcp.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/libs/fast_serial/fast_serial.cmake)

# Sources
set(sources_SRCS
    ${fast_tcp_src}
    ${fast_serial_src}
	${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/server_agregator.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/json_parser.cpp
)

# Include directories for all compilers
set(include_DIRS
    ${fast_tcp_inc}
    ${fast_serial_inc}
    ${CMAKE_CURRENT_SOURCE_DIR}/libs
    ${CMAKE_CURRENT_SOURCE_DIR}/inc
)

# Include directories for each compiler
set(include_c_DIRS
    ${CMAKE_CURRENT_SOURCE_DIR}
)
set(include_cxx_DIRS
    ${CMAKE_CURRENT_SOURCE_DIR}
)

# Create an executable object type
add_executable(${CMAKE_PROJECT_NAME})

# Add sources to executable
target_sources(${CMAKE_PROJECT_NAME} PUBLIC ${sources_SRCS})

# Add include paths
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    ${include_DIRS}
    $<$<COMPILE_LANGUAGE:C>:${include_c_DIRS}>
    $<$<COMPILE_LANGUAGE:CXX>:${include_cxx_DIRS}>
)

target_precompile_headers(${CMAKE_PROJECT_NAME} PRIVATE 
    $<$<COMPILE_LANGUAGE:CXX>:${CMAKE_CURRENT_SOURCE_DIR}/inc/pch.h>
)