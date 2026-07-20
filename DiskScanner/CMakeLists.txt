cmake_minimum_required(VERSION 3.10)
project(DiskScanner LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_compile_options(/utf-8)

add_executable(DiskScanner WIN32
    main.cpp
    resource.h
    app.rc
)
