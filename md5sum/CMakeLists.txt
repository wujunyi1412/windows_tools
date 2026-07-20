cmake_minimum_required(VERSION 3.14)
project(md5sum LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 强制 MSVC 以 UTF-8 编码编译源文件
if(MSVC)
    add_compile_options("/utf-8")
endif()

add_executable(md5sum WIN32
    main.cpp
    app.rc
)

target_link_libraries(md5sum PRIVATE
    comctl32
    advapi32
)
