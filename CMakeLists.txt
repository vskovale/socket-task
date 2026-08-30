cmake_minimum_required(VERSION 3.16)
project(SocketTask LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_subdirectory(library)
add_subdirectory(program1)
add_subdirectory(program2)
