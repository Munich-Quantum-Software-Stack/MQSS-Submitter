set(CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../cmake" ${CMAKE_MODULE_PATH})

find_package(fomac REQUIRED)
#find_package(qdmi REQUIRED)
#find_package(qinfo REQUIRED)

#target_include_directories(SUBMITTER PUBLIC ${CMAKE_BINARY_DIR}/_deps/qdmi-src/include) # do better
target_include_directories(SUBMITTER PUBLIC ${CMAKE_BINARY_DIR}/_deps/fomac-src/include) # do better


add_executable(submitterTest test.cpp)
target_link_libraries(submitterTest SUBMITTER qdmi qinfo fomac LLVM Threads::Threads)
add_test(NAME submitterTest COMMAND submitterTest)
