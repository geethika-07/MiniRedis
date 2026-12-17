cmake_minimum_required(VERSION 3.16)
project(MiniRedisCore LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(mini_redis_core
    src/aof.cpp
    src/store.cpp
    src/tokenizer.cpp
    src/command_handler.cpp
)
target_include_directories(mini_redis_core PUBLIC include)

include(CTest)
if(BUILD_TESTING)
    add_executable(mini_redis_unit_tests tests/unit_tests.cpp)
    target_link_libraries(mini_redis_unit_tests PRIVATE mini_redis_core)
    add_test(NAME mini_redis_unit_tests COMMAND mini_redis_unit_tests)
    set_tests_properties(mini_redis_unit_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
endif()
