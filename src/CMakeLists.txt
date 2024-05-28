set(CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../cmake" ${CMAKE_MODULE_PATH})

find_package(qdmi REQUIRED)

target_include_directories(submitter PUBLIC QDMI_INCLUDE_DIRS)
target_include_directories(submitter PUBLIC QINFO_INCLUDE_DIRS)


target_sources(submitter PRIVATE
    "submitter.cpp"
)

target_link_libraries(submitter PUBLIC qdmi)

