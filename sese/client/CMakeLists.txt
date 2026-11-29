cmake_minimum_required(VERSION 4.0)
project(client)

set(CMAKE_CXX_STANDARD 20)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../external/fmt fmt)

add_executable(client main.cpp)

target_link_libraries(client PRIVATE fmt::fmt)

if (WIN32)
    target_link_libraries(client PRIVATE ws2_32)
endif()

add_compile_options(-finput-charset=UTF-8 -fexec-charset=UTF-8)
