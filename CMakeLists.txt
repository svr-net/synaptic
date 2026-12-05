cmake_minimum_required(VERSION 3.16)
project(synaptic VERSION 0.1.0 DESCRIPTION "synaptic: meaning encoded and decoded by elliptic CGA micro programs" LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
find_package(Threads REQUIRED)

# svr-net/compute's lanes and token identity, all maths and every kernel; svr-net/store's capsules and git store
# (sibling checkouts by default).
set(COMPUTE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../compute" CACHE PATH "the compute component's checkout")
set(STORE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../store" CACHE PATH "the store component's checkout")

add_library(synaptic_lang INTERFACE)
target_include_directories(synaptic_lang INTERFACE include ${COMPUTE_DIR} ${STORE_DIR}/include)
target_link_libraries(synaptic_lang INTERFACE Threads::Threads)

enable_testing()
set(tests say qecga nsphere)
foreach(t ${tests})
  add_executable(test_${t} tests/test_${t}.cpp)
  target_link_libraries(test_${t} synaptic_lang)
  add_test(NAME ${t} COMMAND test_${t})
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
add_test(NAME policy COMMAND test_policy ${CMAKE_CURRENT_SOURCE_DIR} $<TARGET_FILE:qecga_cli>)

# The knowledge engine: English read into the memory by the English grammar agent's program (english_oxford.hpp), kept as capsules in the
# store (svr-net/store: its git store, libgit2), asked in English -- the engine as a command (tools/engine.cpp). Built where the store's checkout and libgit2 are.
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
  add_executable(test_knowledge tests/test_knowledge.cpp)
  target_link_libraries(test_knowledge synaptic_knowledge)
  add_test(NAME knowledge COMMAND test_knowledge)
  # the engine as a command, end to end over a store of its own
  add_test(NAME cli COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_cli.sh $<TARGET_FILE:synaptic-engine>)
  # and the engine linked against no ML runtime
  add_test(NAME policy-engine COMMAND test_policy ${CMAKE_CURRENT_SOURCE_DIR} $<TARGET_FILE:synaptic-engine>)
endif()

# What the English program reads lines as, one line a fact or read (a reader's output compared byte for byte)
add_executable(reader-dump tools/reader_dump.cpp)
target_link_libraries(reader-dump synaptic_lang)
