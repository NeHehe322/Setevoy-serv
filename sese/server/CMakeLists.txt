cmake_minimum_required(VERSION 4.0)
project(server)

set(CMAKE_CXX_STANDARD 20)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../external/fmt fmt)

add_executable(server main.cpp DataBase.cpp Password.cpp)

add_library(sqlite3 STATIC IMPORTED)
set_target_properties(sqlite3 PROPERTIES
    IMPORTED_LOCATION "${CMAKE_CURRENT_SOURCE_DIR}/libs/sqlite3.lib"
)

target_include_directories(server PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/SQLite)

target_link_libraries(server PRIVATE fmt::fmt)

if (WIN32)
    target_link_libraries(server PRIVATE sqlite3 ws2_32 bcrypt)
endif()

add_custom_command(TARGET server POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/SQLite/sqlite3.dll"
    $<TARGET_FILE_DIR:server>
)

add_compile_options(-finput-charset=UTF-8 -fexec-charset=UTF-8)
