cmake_minimum_required(VERSION 3.16)
project(MiniRedisCore LANGUAGES CXX)

find_package(Threads REQUIRED)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(mini_redis_core
    src/aof.cpp
    src/store.cpp
    src/tokenizer.cpp
    src/command_handler.cpp
    src/socket_compat.cpp
    src/tcp_server.cpp
)
target_include_directories(mini_redis_core PUBLIC include)
target_link_libraries(mini_redis_core PUBLIC Threads::Threads)
if(WIN32)
    target_link_libraries(mini_redis_core PUBLIC ws2_32)
endif()

add_executable(mini_redis_server src/main.cpp)
target_link_libraries(mini_redis_server PRIVATE mini_redis_core)

include(CTest)
if(BUILD_TESTING)
    add_executable(mini_redis_unit_tests tests/unit_tests.cpp)
    target_link_libraries(mini_redis_unit_tests PRIVATE mini_redis_core)
    add_test(NAME mini_redis_unit_tests COMMAND mini_redis_unit_tests)
    set_tests_properties(mini_redis_unit_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

    add_executable(mini_redis_tcp_integration_tests tests/tcp_integration_tests.cpp)
    target_link_libraries(mini_redis_tcp_integration_tests PRIVATE mini_redis_core)
    add_test(NAME mini_redis_tcp_integration_tests COMMAND mini_redis_tcp_integration_tests)
endif()
