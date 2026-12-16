cmake_minimum_required(VERSION 3.20)
project(tickets_cpp CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(CURL REQUIRED)

add_executable(deploy cpp/deploy.cpp)
add_executable(tickets_test cpp/tickets_test.cpp)
target_link_libraries(deploy PRIVATE CURL::libcurl)
target_link_libraries(tickets_test PRIVATE CURL::libcurl)
