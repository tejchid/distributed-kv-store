cmake_minimum_required(VERSION 3.10)
project(DistributedKVStore)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -O3 -pthread")

include_directories(${PROJECT_SOURCE_DIR}/include)

set(LIB_SOURCES
    src/consistent_hash.cpp
    src/storage.cpp
    src/server.cpp
    src/client.cpp
)

add_library(dkv SHARED ${LIB_SOURCES})
target_link_libraries(dkv pthread)

add_executable(kvstore_server examples/single_node.cpp)
target_link_libraries(kvstore_server dkv pthread)

add_executable(kvstore_cluster examples/multi_node.cpp)
target_link_libraries(kvstore_cluster dkv pthread)

add_executable(latency_benchmark benchmarks/latency_benchmark.cpp)
target_link_libraries(latency_benchmark dkv pthread)
