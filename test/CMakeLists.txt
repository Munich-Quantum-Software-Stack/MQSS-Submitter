add_executable(submitterTest test.cpp)

target_link_libraries(submitterTest submitter qdmi qinfo LLVM Threads::Threads)
add_test(NAME submitterTest COMMAND submitterTest)
