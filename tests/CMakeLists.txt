cmake_minimum_required(VERSION 3.24)
project(urd_consumer_tests LANGUAGES CXX)

set(structured_layout_build_experimental ON)
add_subdirectory(.. urd)

enable_testing()
add_executable(preprocessor_consumer preprocessor_consumer.cpp)
target_link_libraries(preprocessor_consumer PRIVATE structured_layout::structured_layout)
add_test(NAME preprocessor_consumer COMMAND preprocessor_consumer)

add_executable(layout_initialization regressions.cpp)
target_link_libraries(layout_initialization PRIVATE structured_layout::structured_layout)
add_test(NAME layout_initialization COMMAND layout_initialization)

add_executable(append_rollback append_rollback.cpp)
target_link_libraries(append_rollback PRIVATE structured_layout::experimental_union_named_view)
add_test(NAME append_rollback COMMAND append_rollback)
