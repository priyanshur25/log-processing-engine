cmake_minimum_required(VERSION 3.10)
project(log_engine_cpp)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(log_engine
    src/main.cpp
    src/engine.cpp
)

target_include_directories(log_engine PRIVATE include)
