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

# The GPU's backend (--backend webgpu): compute's simulated QPU, natively -- compute/webgpu/native, Rust on wgpu,
# built with cargo.
option(SYNAPTIC_WEBGPU "Build the webgpu backend: compute's simulated QPU (needs cargo)" OFF)
if(SYNAPTIC_WEBGPU)
  set(COMPUTE_QPU ON CACHE BOOL "" FORCE)
  set(COMPUTE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  add_subdirectory(${COMPUTE_DIR} compute EXCLUDE_FROM_ALL)
  target_link_libraries(synaptic_lang INTERFACE compute::qpu)
endif()

add_executable(synaptic src/main.cpp)
target_link_libraries(synaptic synaptic_lang)

enable_testing()
set(tests synaptic actors learning rule image answers definitions reasoning code direction)
if(SYNAPTIC_WEBGPU)
  list(APPEND tests webgpu)
endif()
foreach(t ${tests})
  add_executable(test_${t} tests/test_${t}.cpp)
  target_link_libraries(test_${t} synaptic_lang)
  if(t STREQUAL "learning")   # its three parts each learn a memory of their own: run side by side (ctest -j)
    foreach(part base batch single)
      add_test(NAME learning-${part} COMMAND test_learning ${part})
    endforeach()
  else()
    add_test(NAME ${t} COMMAND test_${t})
  endif()
endforeach()
if(SYNAPTIC_WEBGPU)
  set_tests_properties(webgpu PROPERTIES SKIP_RETURN_CODE 77)   # no GPU here
endif()
