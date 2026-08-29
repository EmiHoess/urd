cmake_minimum_required(VERSION 3.24)
project(urd_consumer_tests LANGUAGES CXX)

add_subdirectory(.. urd)

enable_testing()
add_executable(preprocessor_consumer preprocessor_consumer.cpp)
target_link_libraries(preprocessor_consumer PRIVATE structured_layout::structured_layout)
add_test(NAME preprocessor_consumer COMMAND preprocessor_consumer)
