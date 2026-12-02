cmake_minimum_required(VERSION 3.16)
project(MultiA_Eletrica LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(multia_eletrica src/main.cpp)
target_include_directories(multia_eletrica PRIVATE include)

if(WIN32)
    target_link_libraries(multia_eletrica PRIVATE ws2_32)
endif()
