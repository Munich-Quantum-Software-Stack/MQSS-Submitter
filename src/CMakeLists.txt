set(CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../cmake" ${CMAKE_MODULE_PATH})

find_package(qdmi REQUIRED)
find_package(qinfo REQUIRED)


target_include_directories(SUBMITTER PUBLIC ${CMAKE_BINARY_DIR}/_deps/qdmi-src/include) # do better
target_include_directories(SUBMITTER PUBLIC ${CMAKE_BINARY_DIR}/_deps/qinfo-src/include) # do better


target_sources(SUBMITTER PRIVATE
    "submitter.cpp"
)

