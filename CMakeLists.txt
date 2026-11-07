cmake_minimum_required(VERSION 3.16)
project(synaptic VERSION 0.1.0 DESCRIPTION "synaptic: an elliptic CGA programming language" LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
find_package(Threads REQUIRED)

# The machine it compiles to: svr-net/compute's fused CPU kernels (a sibling checkout by default).
set(COMPUTE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../compute" CACHE PATH "the compute component's checkout")

add_library(synaptic_lang INTERFACE)
target_include_directories(synaptic_lang INTERFACE include ${COMPUTE_DIR})
target_link_libraries(synaptic_lang INTERFACE Threads::Threads)

add_executable(synaptic src/main.cpp)
target_link_libraries(synaptic synaptic_lang)

enable_testing()
foreach(t synaptic actors)
  add_executable(test_${t} tests/test_${t}.cpp)
  target_link_libraries(test_${t} synaptic_lang)
  add_test(NAME ${t} COMMAND test_${t})
endforeach()
