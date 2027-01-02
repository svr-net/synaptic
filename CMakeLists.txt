cmake_minimum_required(VERSION 3.16)
project(synaptic VERSION 14.9.0 LANGUAGES CXX)

# ---------------------------------------------------------------------------
# Language level: C++20 by default; -DSYNAPTIC_CXX_STANDARD=23 is accepted.
# ---------------------------------------------------------------------------
set(SYNAPTIC_CXX_STANDARD 20 CACHE STRING "C++ standard to build with (20 or 23)")
set(CMAKE_CXX_STANDARD ${SYNAPTIC_CXX_STANDARD})
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(SYNAPTIC_SIMD "Let the compiler use AVX2 for the lanes of the math kernels (x86-64 only; the same digits)" OFF)
option(SYNAPTIC_WASM "Apply Emscripten/WebAssembly flags (extension seam, not verified)" OFF)
option(SYNAPTIC_WERROR "Treat warnings as errors" OFF)
option(SYNAPTIC_TESTS "Build the unit tests (test_synaptic); OFF builds only the library and the command" ON)
option(SYNAPTIC_GPU "Build the Vulkan level of the math backend `gpu` (needs the Vulkan headers and glslangValidator; Vulkan itself is opened at run time)" OFF)

# ---------------------------------------------------------------------------
# Build types: Debug, Release (default), ASan, UBSan, ASanUBSan, TSan, Coverage.
# ---------------------------------------------------------------------------
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS Debug Release ASan UBSan ASanUBSan TSan Coverage)

set(_synaptic_san_common "-O1 -g -fno-omit-frame-pointer")
set(CMAKE_CXX_FLAGS_ASAN "${_synaptic_san_common} -fsanitize=address"
    CACHE STRING "Flags for AddressSanitizer builds" FORCE)
set(CMAKE_CXX_FLAGS_UBSAN "${_synaptic_san_common} -fsanitize=undefined -fno-sanitize-recover=undefined"
    CACHE STRING "Flags for UndefinedBehaviorSanitizer builds" FORCE)
set(CMAKE_CXX_FLAGS_ASANUBSAN
    "${_synaptic_san_common} -fsanitize=address,undefined -fno-sanitize-recover=undefined"
    CACHE STRING "Flags for combined ASan+UBSan builds" FORCE)
set(CMAKE_CXX_FLAGS_TSAN "${_synaptic_san_common} -fsanitize=thread"
    CACHE STRING "Flags for ThreadSanitizer builds" FORCE)
# Coverage (the docker target `coverage`): no optimisation, so that each line is counted where
# it is written; the counters are updated atomically, because the actor runtime and the
# kernels run on several threads; the paths in the notes are absolute, for gcovr. No debug
# information: gcov does not read it, and the programs compiled against the library would be
# tens of megabytes each.
set(CMAKE_CXX_FLAGS_COVERAGE "-O0 --coverage -fprofile-update=atomic -fprofile-abs-path"
    CACHE STRING "Flags for coverage builds" FORCE)
set(CMAKE_EXE_LINKER_FLAGS_COVERAGE "--coverage" CACHE STRING "" FORCE)
set(CMAKE_EXE_LINKER_FLAGS_ASAN "-fsanitize=address" CACHE STRING "" FORCE)
set(CMAKE_EXE_LINKER_FLAGS_UBSAN "-fsanitize=undefined" CACHE STRING "" FORCE)
set(CMAKE_EXE_LINKER_FLAGS_ASANUBSAN "-fsanitize=address,undefined" CACHE STRING "" FORCE)
set(CMAKE_EXE_LINKER_FLAGS_TSAN "-fsanitize=thread" CACHE STRING "" FORCE)
mark_as_advanced(CMAKE_CXX_FLAGS_ASAN CMAKE_CXX_FLAGS_UBSAN CMAKE_CXX_FLAGS_ASANUBSAN
                 CMAKE_CXX_FLAGS_TSAN CMAKE_CXX_FLAGS_COVERAGE CMAKE_EXE_LINKER_FLAGS_ASAN
                 CMAKE_EXE_LINKER_FLAGS_UBSAN CMAKE_EXE_LINKER_FLAGS_ASANUBSAN CMAKE_EXE_LINKER_FLAGS_TSAN
                 CMAKE_EXE_LINKER_FLAGS_COVERAGE)

find_package(Threads REQUIRED)

set(SYNAPTIC_SOURCES
  src/common.cpp
  src/geometry.cpp
  src/link_all.cpp
  src/router.cpp
  src/grammar.cpp
  src/links.cpp
  src/space_file.cpp
  src/math.cpp
  src/math_gpu.cpp
  src/math_qpu.cpp
  src/math_vulkan.cpp
  src/math_webgpu.cpp
  src/quantum.cpp
  src/value.cpp
  src/actor.cpp
  src/kernel.cpp
  src/lexer.cpp
  src/parser.cpp
  src/typecheck.cpp
  src/ir.cpp
  src/codegen.cpp
  src/declared.cpp
  src/wasm.cpp
  src/pack.cpp
  src/engine.cpp
  src/interop.cpp
  src/bench.cpp
  src/ecga.cpp
  src/ecga_ops.cpp
)

set(SYNAPTIC_TEST_SOURCES
  tests/test_synaptic.cpp
  tests/test_common.cpp
  tests/test_tables.cpp
  tests/test_geometry.cpp
  tests/test_link_all.cpp
  tests/test_router.cpp
  tests/test_put.cpp
  tests/test_parts.cpp
  tests/test_reading.cpp
  tests/test_igl.cpp
  tests/test_space.cpp
  tests/test_quantum.cpp
  tests/test_actor.cpp
  tests/test_language.cpp
  tests/test_engine.cpp
  tests/test_library.cpp
  tests/test_math.cpp
  tests/test_ecga_kernels.cpp
  tests/test_wasm.cpp
  tests/test_ecga.cpp
  tests/test_par.cpp
  tests/test_channels.cpp
  tests/test_spans.cpp
  tests/test_grammar.cpp
  tests/test_links.cpp
  tests/test_byte_scan.cpp
  tests/test_cov_a1.cpp
  tests/test_cov_a2.cpp
  tests/test_cov_c_front.cpp
  tests/test_cov_c_codegen.cpp
  tests/test_cov_c_native.cpp
  tests/test_cov_d_quantum.cpp
  tests/test_cov_d_geometry.cpp
  tests/test_cov_d_pack.cpp
  tests/test_cov_d_fuse.cpp
  tests/test_cov_d_math.cpp
  tests/test_cov_d_ecga.cpp
  tests/test_cov_d_space.cpp
  tests/test_cov_d_actor.cpp
  tests/test_cov_d_actor_log.cpp
  tests/test_cov_b_value.cpp
  tests/test_cov_b_interop.cpp
  tests/test_cov_b_engine.cpp
  tests/test_cov_b_native.cpp
)

function(synaptic_configure target)
  target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
  # Each `*`, `+` and `-` of a Float rounds on its own, as in a compiled program (see `build`
  # in src/main.cpp): no multiply-add fused by the compiler.
  target_compile_options(${target} PRIVATE -ffp-contract=off)
  # A section for each function and each table: a compiled program is linked with the runtime library, and the linker
  # leaves out of it, and out of the command, what nothing reaches.
  target_compile_options(${target} PRIVATE -ffunction-sections -fdata-sections)
  if(APPLE)
    target_link_options(${target} PRIVATE -Wl,-dead_strip)
  else()
    target_link_options(${target} PRIVATE -Wl,--gc-sections)
  endif()
  if(SYNAPTIC_WERROR)
    target_compile_options(${target} PRIVATE -Werror)
  endif()
  if(SYNAPTIC_SIMD)
    target_compile_options(${target} PRIVATE -mavx2)
    target_compile_definitions(${target} PRIVATE SYNAPTIC_SIMD_AVX2=1)
  endif()
  if(SYNAPTIC_WASM)
    if(EMSCRIPTEN)
      target_compile_options(${target} PRIVATE -pthread)
      target_link_options(${target} PRIVATE -pthread -sPROXY_TO_PTHREAD=1 -sALLOW_MEMORY_GROWTH=1)
    else()
      message(WARNING "SYNAPTIC_WASM=ON without the Emscripten toolchain has no effect "
                      "(configure with emcmake). This path is an unverified seam.")
    endif()
  endif()
endfunction()

# The library's modules, written in Synaptic (library/), go into the compiler as text.
set(_synaptic_library ${CMAKE_CURRENT_BINARY_DIR}/generated/library.cpp)
file(GLOB _synaptic_modules CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/library/*.synaptic)
add_custom_command(
  OUTPUT ${_synaptic_library}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/generated
  COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/library/embed.sh > ${_synaptic_library}
  DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/library/embed.sh ${_synaptic_modules}
  COMMENT "Putting the library's modules together")
# No line of it is code, and gcovr reads no file of 10,000 lines.
set_source_files_properties(${_synaptic_library} PROPERTIES COMPILE_OPTIONS
  "$<$<CONFIG:Coverage>:-fno-profile-arcs>;$<$<CONFIG:Coverage>:-fno-test-coverage>")

add_library(synaptic_objects OBJECT ${SYNAPTIC_SOURCES} ${_synaptic_library})
target_include_directories(synaptic_objects PUBLIC include PRIVATE src)
target_link_libraries(synaptic_objects PUBLIC Threads::Threads)
synaptic_configure(synaptic_objects)
# -O2 where CMake's Release says -O3: programs, which carry parts of this library, are an eighth smaller. The loops of the
# kernels are unrolled by hand and compiled for each width of register, so they are as fast.
target_compile_options(synaptic_objects PRIVATE $<$<CONFIG:Release>:-O2>)

# The reader of texts (`read_into`) is a program in Synaptic, src/reading.synaptic. A first `synaptic`, which reads no text,
# makes C++ of it, and that is compiled into the library: a program that reads a text has it as it is. It is compiled as
# `synaptic build` compiles a program, whatever the build type (the sanitizers' flags stay, coverage counts src/ alone).
add_executable(synaptic_first src/main.cpp)
target_include_directories(synaptic_first PRIVATE src)
target_link_libraries(synaptic_first PRIVATE synaptic_objects)
target_compile_definitions(synaptic_first PRIVATE SYNAPTIC_FIRST=1)
synaptic_configure(synaptic_first)
set(_synaptic_reading ${CMAKE_CURRENT_BINARY_DIR}/generated/reading.cpp)
add_custom_command(
  OUTPUT ${_synaptic_reading}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/generated
  COMMAND synaptic_first emit-cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/reading.synaptic --part reading_program -o ${_synaptic_reading}
  DEPENDS synaptic_first ${CMAKE_CURRENT_SOURCE_DIR}/src/reading.synaptic
  COMMENT "Making C++ of the reader of texts")
set_source_files_properties(${_synaptic_reading} PROPERTIES COMPILE_OPTIONS
  "-O2;-w;$<$<CONFIG:Coverage>:-fno-profile-arcs>;$<$<CONFIG:Coverage>:-fno-test-coverage>")

add_library(synaptic_lib STATIC $<TARGET_OBJECTS:synaptic_objects> ${_synaptic_reading})
set_target_properties(synaptic_lib PROPERTIES OUTPUT_NAME synaptic)
target_include_directories(synaptic_lib PUBLIC include PRIVATE src)
target_link_libraries(synaptic_lib PUBLIC Threads::Threads)
synaptic_configure(synaptic_lib)
if(SYNAPTIC_GPU)
  # The compute shader of the `gpu` level, compiled to SPIR-V here and kept in the engine as an
  # array (math_gpu_spirv.h): at run time it is only loaded. Vulkan is opened with dlopen.
  find_package(Vulkan REQUIRED COMPONENTS glslangValidator)
  set(_synaptic_spirv ${CMAKE_CURRENT_BINARY_DIR}/generated/math_gpu_spirv.h)
  add_custom_command(
    OUTPUT ${_synaptic_spirv}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/generated
    COMMAND ${Vulkan_GLSLANG_VALIDATOR_EXECUTABLE} -V --target-env vulkan1.0 --vn synaptic_gpu_spirv
            -o ${_synaptic_spirv} ${CMAKE_CURRENT_SOURCE_DIR}/src/math_gpu.comp
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/math_gpu.comp
    COMMENT "Compiling the compute shader of the gpu level to SPIR-V")
  target_sources(synaptic_objects PRIVATE ${_synaptic_spirv})
  target_include_directories(synaptic_objects PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated ${Vulkan_INCLUDE_DIRS})
  target_compile_definitions(synaptic_objects PRIVATE SYNAPTIC_GPU=1)
  target_link_libraries(synaptic_objects PUBLIC ${CMAKE_DL_LIBS})
  target_link_libraries(synaptic_lib PUBLIC ${CMAKE_DL_LIBS})
endif()

add_executable(synaptic_cli src/main.cpp)
set_target_properties(synaptic_cli PROPERTIES OUTPUT_NAME synaptic)
target_include_directories(synaptic_cli PRIVATE src)
target_link_libraries(synaptic_cli PRIVATE synaptic_lib)
synaptic_configure(synaptic_cli)

if(SYNAPTIC_TESTS)
  # Objects of their own that wait for `synaptic_first` and not for the library: they are compiled while the reader, one long
  # file, is.
  add_library(synaptic_test_objects OBJECT ${SYNAPTIC_TEST_SOURCES})
  target_include_directories(synaptic_test_objects PRIVATE include src tests)
  target_link_libraries(synaptic_test_objects PUBLIC Threads::Threads)
  target_compile_definitions(synaptic_test_objects PRIVATE
    SYNAPTIC_EXAMPLES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/examples"
    SYNAPTIC_DOCS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/docs")
  synaptic_configure(synaptic_test_objects)
  add_dependencies(synaptic_test_objects synaptic_first)
  add_executable(test_synaptic $<TARGET_OBJECTS:synaptic_test_objects>)
  target_link_libraries(test_synaptic PRIVATE synaptic_lib)
  synaptic_configure(test_synaptic)
  if(CMAKE_BUILD_TYPE STREQUAL "Coverage")
    # Every inline function of the headers, emitted whether or not anything calls it, so that
    # one nothing calls counts as not covered rather than not being seen at all.
    target_sources(synaptic_test_objects PRIVATE tests/coverage_headers.cpp)
    set_source_files_properties(tests/coverage_headers.cpp PROPERTIES COMPILE_OPTIONS -fkeep-inline-functions)
  endif()
endif()

# `synaptic build` looks for the headers and the library beside the binary:
#   <prefix>/bin/synaptic   <prefix>/include/synaptic/*.hpp   <prefix>/lib/libsynaptic.a
install(TARGETS synaptic_cli RUNTIME DESTINATION bin)
install(TARGETS synaptic_lib ARCHIVE DESTINATION lib)
install(DIRECTORY include/synaptic DESTINATION include)
# What `read_into` reads English by: <prefix>/grammar
install(FILES grammar/en.grammar grammar/en.words DESTINATION grammar)

if(SYNAPTIC_TESTS)
  enable_testing()
  add_test(NAME test_synaptic COMMAND test_synaptic)
endif()
