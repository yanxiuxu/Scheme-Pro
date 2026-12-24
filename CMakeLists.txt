# 本作业：Scheme 子集的解释器
cmake_minimum_required(VERSION 3.28)
project(Scheme_Pro LANGUAGES CXX)

# C++23；不依赖编译器扩展
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# MSVC 下按 UTF-8 读源码，避免中文注释乱码
if(MSVC)
    add_compile_options(/utf-8)
endif()

# 公共工具库：异常、环境、Datum
add_library(UTILITY
    src/Exception.cpp
    src/Frame.cpp
    src/Datum.cpp
)
target_include_directories(UTILITY PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

# 解释器核心库：Reader / Analyzer / Evaluator / Expander
add_library(SCHEME_LIB
    src/Reader.cpp
    src/Analyzer.cpp
    src/Evaluator.cpp
    src/Expander.cpp
)
target_include_directories(SCHEME_LIB PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(SCHEME_LIB PUBLIC UTILITY)

# 交互式解释器入口
add_executable(SCHEME_INT src/main.cpp)
target_link_libraries(SCHEME_INT PRIVATE SCHEME_LIB)

# OJ 驱动入口，要求输出到仓库根目录
add_executable(code src/oj_main.cpp)
target_link_libraries(code PRIVATE SCHEME_LIB)
set_target_properties(code PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR})
