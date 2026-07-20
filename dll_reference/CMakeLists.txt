cmake_minimum_required(VERSION 3.14)
project(dll_reference LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options("/utf-8")
endif()

add_executable(dll_reference WIN32
    main.cpp
    app.rc
)

target_link_libraries(dll_reference PRIVATE
    comctl32
)
