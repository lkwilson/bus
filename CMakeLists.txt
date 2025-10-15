cmake_minimum_required(VERSION 3.15)
project(BoostIOExample VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Boost REQUIRED COMPONENTS system)

add_executable(io_example src/main.cpp)

target_link_libraries(io_example 
    PRIVATE 
    Boost::system
)

target_include_directories(io_example 
    PRIVATE 
    ${Boost_INCLUDE_DIRS}
)

install(TARGETS io_example DESTINATION bin)
