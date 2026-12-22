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
    src/json_util.cpp
    src/socket_compat.cpp
    src/tcp_server.cpp
)
target_include_directories(mini_redis_core PUBLIC include)
target_link_libraries(mini_redis_core PUBLIC Threads::Threads)
if(WIN32)
    target_link_libraries(mini_redis_core PUBLIC ws2_32)
endif()

add_executable(mini_redis_server src/main.cpp)
target_sources(mini_redis_server PRIVATE src/http_gateway.cpp)
target_include_directories(mini_redis_server PRIVATE third_party)
target_link_libraries(mini_redis_server PRIVATE mini_redis_core)
if(WIN32)
    target_compile_definitions(mini_redis_server PRIVATE _WIN32_WINNT=0x0A00)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(mini_redis_unit_tests tests/unit_tests.cpp)
    target_link_libraries(mini_redis_unit_tests PRIVATE mini_redis_core)
    add_test(NAME mini_redis_unit_tests COMMAND mini_redis_unit_tests)
    set_tests_properties(mini_redis_unit_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

    add_executable(mini_redis_tcp_integration_tests tests/tcp_integration_tests.cpp)
    target_link_libraries(mini_redis_tcp_integration_tests PRIVATE mini_redis_core)
    add_test(NAME mini_redis_tcp_integration_tests COMMAND mini_redis_tcp_integration_tests)

    add_executable(mini_redis_http_lifecycle_tests tests/http_gateway_lifecycle_tests.cpp src/http_gateway.cpp)
    target_include_directories(mini_redis_http_lifecycle_tests PRIVATE third_party)
    target_link_libraries(mini_redis_http_lifecycle_tests PRIVATE mini_redis_core)
    if(WIN32)
        target_compile_definitions(mini_redis_http_lifecycle_tests PRIVATE _WIN32_WINNT=0x0A00)
    endif()
    add_test(NAME mini_redis_http_lifecycle_tests COMMAND mini_redis_http_lifecycle_tests)
endif()
