cmake_minimum_required(VERSION 3.16)
project(synaptic VERSION 0.1.0 DESCRIPTION "synaptic: an elliptic CGA programming language" LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
find_package(Threads REQUIRED)

# The machine it compiles to: svr-net/compute's adaptive operator network and machine on its fused kernels (a sibling
# checkout by default).
set(COMPUTE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../compute" CACHE PATH "the compute component's checkout")

add_library(synaptic_lang INTERFACE)
target_include_directories(synaptic_lang INTERFACE include ${COMPUTE_DIR})
target_link_libraries(synaptic_lang INTERFACE Threads::Threads)

# The operator network's scans on a GPU (compute/qpu.hpp: compute/webgpu/native, Rust on wgpu, built with cargo).
# Without it, or where the machine has no GPU of its own, the scans run on the CPU's fused kernels.
option(SYNAPTIC_QPU "Build with compute's GPU kernels (needs cargo)" OFF)
if(SYNAPTIC_QPU)
  set(COMPUTE_QPU ON CACHE BOOL "" FORCE)
  set(COMPUTE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  add_subdirectory(${COMPUTE_DIR} compute EXCLUDE_FROM_ALL)
  target_link_libraries(synaptic_lang INTERFACE compute::qpu)
endif()

add_executable(synaptic src/main.cpp)
target_link_libraries(synaptic synaptic_lang)

enable_testing()
set(tests synaptic actors learning rule image answers definitions reasoning code direction kept skills say compose engine capsule qecga)
foreach(t ${tests})
  add_executable(test_${t} tests/test_${t}.cpp)
  target_link_libraries(test_${t} synaptic_lang)
  if(t STREQUAL "learning")   # its parts each learn a memory of their own: run side by side (ctest -j)
    foreach(part base batch single many)
      add_test(NAME learning-${part} COMMAND test_learning ${part})
    endforeach()
  else()
    add_test(NAME ${t} COMMAND test_${t})
  endif()
endforeach()

# The multivector elliptic CGA meaning-capsule engine (include/qecga) from the command line, its scripts end to end, and
# a golden set answered by it (words read at its edge by the English program)
add_executable(qecga_cli tools/qecga_cli.cpp)
target_link_libraries(qecga_cli synaptic_lang)
add_test(NAME qecga-cli COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_qecga_cli.sh $<TARGET_FILE:qecga_cli>)
add_executable(qecga-golden tools/qecga_golden.cpp)
target_link_libraries(qecga-golden synaptic_lang)

# The owner's rule on method, checked mechanically: no ML method, model, tokenizer, weights or randomness in the code,
# and the programs built linked against no ML runtime.
add_executable(test_policy tests/test_policy.cpp)
add_test(NAME policy COMMAND test_policy ${CMAKE_CURRENT_SOURCE_DIR} $<TARGET_FILE:synaptic>)

# The knowledge engine: English read into the memory by the English program (english_syn.hpp), kept as capsules in the
# store (svr-net/store: its git store, libgit2), asked in English -- what ui's server runs. Built where the store's checkout and libgit2 are.
set(STORE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../store" CACHE PATH "the store component's checkout")
find_package(PkgConfig)
if(PkgConfig_FOUND)
  pkg_check_modules(LIBGIT2 IMPORTED_TARGET libgit2)
endif()
if(LIBGIT2_FOUND AND EXISTS ${STORE_DIR}/src/git_store.cpp)
  add_library(synaptic_knowledge src/knowledge.cpp ${STORE_DIR}/src/git_store.cpp)
  target_include_directories(synaptic_knowledge PUBLIC ${STORE_DIR}/include)
  target_link_libraries(synaptic_knowledge PUBLIC synaptic_lang PkgConfig::LIBGIT2)
  add_executable(synaptic-engine tools/engine.cpp)
  target_compile_definitions(synaptic-engine PRIVATE SYNAPTIC_ENGINE_MAIN)
  target_link_libraries(synaptic-engine synaptic_knowledge)
  add_executable(programs-measure tools/programs_measure.cpp)   # compiling every concept's programs vs reading them back
  target_link_libraries(programs-measure synaptic_knowledge)
  add_executable(test_knowledge tests/test_knowledge.cpp)
  target_link_libraries(test_knowledge synaptic_knowledge)
  add_test(NAME knowledge COMMAND test_knowledge)
  # the engine as a command, end to end over a store of its own (what ui's server runs)
  add_test(NAME cli COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_cli.sh $<TARGET_FILE:synaptic-engine>)
  # and the engine linked against no ML runtime
  add_test(NAME policy-engine COMMAND test_policy ${CMAKE_CURRENT_SOURCE_DIR} $<TARGET_FILE:synaptic-engine>)
endif()
