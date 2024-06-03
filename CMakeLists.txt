cmake_minimum_required(VERSION 3.22)

project(Submitter
        VERSION 0.1
        DESCRIPTION "Submitter")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_FLAGS "-g")

add_library(submitter SHARED)
target_include_directories(submitter PUBLIC include)

find_package(LLVM REQUIRED CONFIG)
include_directories(${LLVM_INCLUDE_DIRS})
add_definitions(${LLVM_DEFINITIONS})

find_package(Threads REQUIRED)
target_link_libraries(submitter PUBLIC Threads::Threads)

add_subdirectory(src)
add_subdirectory(test)