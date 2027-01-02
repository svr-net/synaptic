# syntax=mirror.gcr.io/docker/dockerfile:1@sha256:572cebbc2b15e6f84c077742952674889cb63cd5e9b80abdffcbe587b6f19183
# Synaptic is built and tested through this file only.
#
#   docker build --target test     -o out .   g++ Release, warnings are errors; runs test_synaptic as one process for
#                                             each processor (tests/run_tests.sh), then the binary on every example
#                                             and command (tests/cli.sh), every program of the website against the
#                                             page that shows it (tests/site.sh), and the source for locks, of which
#                                             it has none (tests/locks.sh)
#   docker build --target clang    -o out .   the same with clang++
#   docker build --target sanitize -o out .   AddressSanitizer + UndefinedBehaviorSanitizer run of the tests
#   docker build --target tsan     -o out .   ThreadSanitizer run of the tests
#   docker build --target bench    -o out .   EC-HNSW recall / hops / latency and circuit benchmarks (measured in the build)
#   docker build --target native-bench -o out .  bench/: interpreter, native executable and hand-written C++, timed
#   docker build --target gpu      -o out .   built with the Vulkan level of the math backend `gpu`
#                                             (-DSYNAPTIC_GPU=ON) and run on Mesa's lavapipe, a Vulkan
#                                             device in software: every test, the levels timed, programs
#                                             on `gpu` and `qpu` against the CPU (tests/gpu.sh)
#   docker build --target cli      -o out .   the synaptic binary alone
#   docker build --target coverage -o out .   lines, functions and branches of src/ and include/ that the unit tests,
#                                             tests/cli.sh, tests/native.sh and tests/site.sh run (gcovr): summary.txt, files.txt,
#                                             missing.txt, exclusions.txt; CI holds it to tests/coverage-floor.txt and the runs to passing
#   docker build --target direct   -o out .   the plain g++ command of the README, then one example
#   docker build --target native   -o out .   `synaptic build`: every example, every program of docs/language.md and
#                                             tests/native/ compiled ahead of time, compared with the interpreter;
#                                             --build-arg SYNAPTIC_SHARD=i/n takes part i of n (so does wasm)
#   docker build --target dist     -o out .   the release build: synaptic-<version>-linux-x86_64.tar.gz and its
#                                             .sha256, made here, then unpacked and used on another system
#   docker build --target wasm     -o out .   `synaptic build --target wasm`: the same programs compiled to WebAssembly
#                                             by Emscripten and run by Node.js, compared with the interpreter
#   docker build --target grammar  -o out .   the English grammar of grammar/: every entry asked of the index, and the sentences of
#                                             tests/grammar/ read by it (tests/grammar.sh)
#   docker build --target browser  -o out .   `synaptic build --target wasm --lib`: the libraries of
#                                             tests/native/exported/ called from a page in headless Chromium
#
# And of meaning/, the program that reads text into facts (its sources in meaning/src/engine, compiled by the compiler built here):
#
#   docker build --target meaning  -o out .   its tests: meaning/tests/engine, tests/cli.sh (the executable) and
#                                             tests/index_test.mjs
#   docker build --target tools    -o out .   the `meaning` executable, and what it reads by in grammar/
#   docker build --target meaning-wasm -o out .  the page's WebAssembly library under Node.js (meaning/tests/wasm_test.mjs)
#   docker build --target quality  -o out .   the quality gate: tests/quality scored, the report in out/quality.md
#   docker build --target meaning-coverage -o out .  which lines of the engine its tests run, 95 of 100 at least
#   docker build --target website  -o _site . the website: the pages site/build.synaptic makes, and in meaning/ the engine
#                                             of the page ask.html, and in brain/ that of brain.html
#
# Each target writes what it measured into the output directory (test.txt, cli.txt, bench.txt, ...).
# The base image is pinned by digest and taken from Google's mirror of Docker Hub. So is the image the release
# build is tried on, which must not be the one that builds it.
# The Emscripten of the targets `wasm` and `browser`: `wasm-toolchain` is Ubuntu's, `wasm-toolchain-new` a recent one.
ARG WASM_TOOLCHAIN=wasm-toolchain
ARG DIST_CHECK_IMAGE=mirror.gcr.io/library/debian:13-slim@sha256:8aa5a7bf5a1955bddbe7d74fcdd0b91ab30e74362a8b73af672b0481b35b44a0
# Each stage installs only what it uses: g++, cmake and make here (326 MB on the base image),
# clang only for the clang target, Emscripten only for WebAssembly, a headless Chromium only
# for the browser.
FROM mirror.gcr.io/library/ubuntu:24.04@sha256:b70dd3c4c01054b2d52f59986b17a9b070612a0a8eee1bc8a8dde885bd120e18 AS toolchain
RUN apt-get update \
 && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends g++ cmake make ccache \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /app
# Compiles go through ccache, kept in a BuildKit cache mount (CCACHE below): a build whose
# tree differs in a few files compiles only those, here and in every other worktree's build.
# CI starts with an empty mount, so there it changes nothing.
ENV CCACHE_DIR=/root/.cache/ccache CCACHE_MAXSIZE=1500M CCACHE_BASEDIR=/app

# Each stage copies only what it reads, so that a layer is used again (here and from the cache of
# CI) until what it was made from changes: the command and the library are compiled from
# CMakeLists.txt, include/, src/ and library/ alone; the unit tests add the sources of tests/; the
# examples, the documents and the scripts come in after the compiling, where they are run.
FROM toolchain AS cli-sources
COPY CMakeLists.txt ./
COPY include/ include/
COPY library/ library/
COPY src/ src/

FROM cli-sources AS sources
COPY tests/*.cpp tests/*.hpp tests/
COPY grammar/en.grammar grammar/en.words grammar/

# --- g++ Release -------------------------------------------------------------
# The command and the library alone (SYNAPTIC_TESTS=OFF): what native, wasm and browser use.
FROM cli-sources AS cli-build
RUN --mount=type=cache,id=synaptic-ccache,target=/root/.cache/ccache cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DSYNAPTIC_WERROR=ON -DSYNAPTIC_TESTS=OFF -DCMAKE_CXX_COMPILER_LAUNCHER=ccache > /dev/null \
 && { cmake --build build -j"$(nproc)" > /build.txt 2>&1; s=$?; cat /build.txt; [ $s -eq 0 ]; } \
 && ! grep -q 'warning:' /build.txt

# The same build with the unit tests added: the objects of the library are kept.
FROM cli-build AS gcc-build
COPY tests/*.cpp tests/*.hpp tests/
RUN --mount=type=cache,id=synaptic-ccache,target=/root/.cache/ccache cmake -S . -B build -DSYNAPTIC_TESTS=ON > /dev/null \
 && { cmake --build build -j"$(nproc)" > /tests-build.txt 2>&1; s=$?; cat /tests-build.txt; cat /tests-build.txt >> /build.txt; [ $s -eq 0 ]; } \
 && ! grep -q 'warning:' /build.txt

# What the tests and the release build read when they run.
FROM gcc-build AS gcc-tree
COPY grammar/en.grammar grammar/en.words grammar/
COPY tests/ tests/
COPY examples/ examples/
COPY docs/ docs/
COPY README.md ./

# The unit tests as one process for each processor (tests/run_tests.sh), each test once.
FROM gcc-tree AS gcc-run
RUN mkdir -p /out && cp /build.txt /out/build.txt \
 && { sh tests/run_tests.sh build/test_synaptic > /out/test.txt 2>&1; s=$?; if [ $s -eq 0 ]; then tail -n 60 /out/test.txt; else cat /out/test.txt; fi; exit $s; }
# The binary itself: every example, every rejected program, one pass over each command.
RUN { sh tests/cli.sh /app/build/synaptic /app/examples > /out/cli.txt 2>&1; s=$?; cat /out/cli.txt; exit $s; }
# The website: every program its pages show runs and prints what the page says, and the page of
# every function has an entry for each built-in, gate and library function (tests/site.sh).
# site/ comes in last, so that a change to the site builds nothing again. The page of the code counts the lines of meaning/.
COPY meaning/ meaning/
COPY site/ site/
RUN { sh tests/site.sh /app/build/synaptic /app/site /app/src > /out/site.txt 2>&1; s=$?; cat /out/site.txt; exit $s; }
# No lock in the source, in C++ or in JavaScript: threads wait by spinning and compare-exchange alone (tests/locks.sh).
RUN { sh tests/locks.sh /app > /out/locks.txt 2>&1; s=$?; cat /out/locks.txt; exit $s; }

FROM scratch AS test
COPY --from=gcc-run /out/ /

FROM scratch AS cli
COPY --from=cli-build /app/build/synaptic /synaptic

# --- clang++ Release ---------------------------------------------------------
# clang (377 MB) in a stage of its own, under the sources rather than over them, so that a
# change to the sources does not install it again.
FROM toolchain AS clang-toolchain
RUN apt-get update \
 && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends clang \
 && rm -rf /var/lib/apt/lists/*

FROM clang-toolchain AS clang-build
COPY --from=sources /app /app
RUN --mount=type=cache,id=synaptic-ccache,target=/root/.cache/ccache cmake -S . -B build -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release -DSYNAPTIC_WERROR=ON -DCMAKE_CXX_COMPILER_LAUNCHER=ccache > /dev/null \
 && { cmake --build build -j"$(nproc)" > /build.txt 2>&1; s=$?; cat /build.txt; [ $s -eq 0 ]; } \
 && ! grep -q 'warning:' /build.txt
COPY tests/ tests/
COPY examples/ examples/
COPY docs/ docs/
COPY README.md ./
RUN mkdir -p /out && cp /build.txt /out/build.txt \
 && { sh tests/run_tests.sh build/test_synaptic > /out/test.txt 2>&1; s=$?; if [ $s -eq 0 ]; then tail -n 60 /out/test.txt; else cat /out/test.txt; fi; exit $s; }

FROM scratch AS clang
COPY --from=clang-build /out/ /

# --- sanitizers ----------------------------------------------------------------
FROM sources AS sanitize-build
RUN --mount=type=cache,id=synaptic-ccache,target=/root/.cache/ccache cmake -S . -B build -DCMAKE_BUILD_TYPE=ASanUBSan -DCMAKE_CXX_COMPILER_LAUNCHER=ccache > /dev/null && cmake --build build -j"$(nproc)" --target test_synaptic
COPY tests/ tests/
COPY examples/ examples/
COPY docs/ docs/
COPY README.md ./
RUN mkdir -p /out \
 && { ASAN_OPTIONS=detect_leaks=1 sh tests/run_tests.sh build/test_synaptic > /out/test.txt 2>&1; s=$?; if [ $s -eq 0 ]; then tail -n 60 /out/test.txt; else cat /out/test.txt; fi; exit $s; }

FROM scratch AS sanitize
COPY --from=sanitize-build /out/ /

FROM sources AS tsan-build
RUN --mount=type=cache,id=synaptic-ccache,target=/root/.cache/ccache cmake -S . -B build -DCMAKE_BUILD_TYPE=TSan -DCMAKE_CXX_COMPILER_LAUNCHER=ccache > /dev/null && cmake --build build -j"$(nproc)" --target test_synaptic
COPY tests/ tests/
COPY examples/ examples/
COPY docs/ docs/
COPY README.md ./
RUN mkdir -p /out \
 && { TSAN_OPTIONS=halt_on_error=1 sh tests/run_tests.sh build/test_synaptic > /out/test.txt 2>&1; s=$?; if [ $s -eq 0 ]; then tail -n 60 /out/test.txt; else cat /out/test.txt; fi; exit $s; }

FROM scratch AS tsan
COPY --from=tsan-build /out/ /

# --- the Vulkan level of the math backend `gpu` -----------------------------------------------
# Mesa's lavapipe (Vulkan in software on the CPU, through LLVM; it does 64-bit floats), the
# Vulkan loader and headers, and glslang, which compiles the compute shader to SPIR-V when the
# engine is built: Ubuntu 24.04's packages, about 230 MB on the toolchain. No GPU is needed, so
# GitHub's runners can run it too.
FROM toolchain AS gpu-toolchain
RUN apt-get update \
 && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends mesa-vulkan-drivers libvulkan-dev glslang-tools \
 && rm -rf /var/lib/apt/lists/*

FROM gpu-toolchain AS gpu-build
COPY --from=sources /app /app
RUN --mount=type=cache,id=synaptic-ccache,target=/root/.cache/ccache cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DSYNAPTIC_WERROR=ON -DSYNAPTIC_GPU=ON -DCMAKE_CXX_COMPILER_LAUNCHER=ccache > /dev/null \
 && { cmake --build build -j"$(nproc)" > /build.txt 2>&1; s=$?; cat /build.txt; [ $s -eq 0 ]; } \
 && ! grep -q 'warning:' /build.txt
COPY tests/ tests/
COPY examples/ examples/
COPY docs/ docs/
COPY README.md ./
RUN mkdir -p /out && { sh tests/gpu.sh /app/build > /out/gpu.txt 2>&1; s=$?; cat /out/gpu.txt; exit $s; }

FROM scratch AS gpu
COPY --from=gpu-build /out/ /

# --- the plain commands of docs/building.md, without CMake --------------------------
# A `synaptic` without the reader of texts, which is made with it (CMakeLists.txt, Makefile).
FROM cli-sources AS direct-build
COPY examples/ examples/
RUN sh library/embed.sh > library.cpp \
 && g++ -std=c++20 -O2 -DSYNAPTIC_FIRST -ffp-contract=off -Wall -Wextra -Wpedantic -Werror -Iinclude -Isrc src/*.cpp library.cpp -o synaptic -pthread \
 && mkdir -p /out && ./synaptic run examples/tour.synaptic > /out/direct.txt \
 && cmp /out/direct.txt examples/tour.expected && cat /out/direct.txt

FROM scratch AS direct
COPY --from=direct-build /out/ /

# --- ahead-of-time compiled programs against the interpreter ---------------------------
# The command and the library installed, as `synaptic build` finds them: no unit tests compiled.
FROM cli-build AS installed
COPY grammar/en.grammar grammar/en.words grammar/
RUN cmake --install build --prefix /opt/synaptic > /dev/null

# --- the English grammar -----------------------------------------------------------------
FROM installed AS grammar-run
COPY grammar/ grammar/
COPY tests/grammar.sh tests/
COPY tests/grammar/ tests/grammar/
RUN mkdir -p /out \
 && { sh tests/grammar.sh /opt/synaptic/bin/synaptic /app /out > /out/grammar.txt 2>&1; s=$?; cat /out/grammar.txt; exit $s; }

FROM scratch AS grammar
COPY --from=grammar-run /out/ /

# SYNAPTIC_SHARD=i/n takes part i of n of the programs (tests/native.sh), so that CI runs the
# parts as jobs side by side; 1/1, the default, is all of them.
FROM installed AS native-run
ARG SYNAPTIC_SHARD=1/1
COPY tests/ tests/
COPY examples/ examples/
COPY docs/ docs/
RUN mkdir -p /out \
 && { SYNAPTIC_SHARD=$SYNAPTIC_SHARD sh tests/native.sh /opt/synaptic/bin/synaptic /app/examples /app/docs/language.md /app/tests/native > /out/native.txt 2>&1; s=$?; cat /out/native.txt; exit $s; }

FROM scratch AS native
COPY --from=native-run /out/ /

FROM native-run AS native-bench-run
COPY bench/ bench/
RUN { sh tests/native_bench.sh /opt/synaptic/bin/synaptic /app/bench > /out/native_bench.txt 2>&1; s=$?; cat /out/native_bench.txt; exit $s; }

FROM scratch AS native-bench
COPY --from=native-bench-run /out/ /

# --- test coverage ---------------------------------------------------------------
# The library, the command and the unit tests built for coverage (CMake build type Coverage:
# -O0 --coverage), then what the other targets run, on that build: the unit tests (one
# process for each processor), the command-line checks (tests/cli.sh), and every example,
# every program of docs/language.md and every program of tests/native/, run by the interpreter
# and compiled (tests/native.sh), and the programs of the website (tests/site.sh). Programs
# are compiled by tests/coverage_cxx.sh, g++ with --coverage, against the library of this
# build, so that what they run of native.hpp and of the library is counted too. gcovr counts the lines of src/ and include/ that hold code
# (--exclude-noncode-lines: not a line that is only a brace, where g++ puts clean-up that only
# an exception runs), the functions, and the branches that are not an exception's
# (--exclude-throw-branches); tests/coverage_report.py writes the reports. A line that cannot
# run in this build is marked GCOVR_EXCL_LINE (or GCOVR_EXCL_START ... GCOVR_EXCL_STOP) with
# the reason in the same comment; exclusions.txt lists each. A run that fails is shown and
# noted in summary.txt, and the reports are still made; CI then fails for it (tests/coverage_runs.sh),
# and holds the coverage to tests/coverage-floor.txt (tests/coverage_floor.sh).
# SYNAPTIC_TIMEOUT: the seconds a program may run, here, where nothing is optimised.
FROM toolchain AS coverage-tools
RUN apt-get update \
 && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends gcovr \
 && rm -rf /var/lib/apt/lists/*

FROM coverage-tools AS coverage-build
COPY --from=sources /app /app
RUN --mount=type=cache,id=synaptic-ccache,target=/root/.cache/ccache date +%s > /start \
 && cmake -S . -B build -DCMAKE_BUILD_TYPE=Coverage -DSYNAPTIC_WERROR=ON -DCMAKE_CXX_COMPILER_LAUNCHER=ccache > /dev/null \
 && { cmake --build build -j"$(nproc)" > /build.txt 2>&1; s=$?; cat /build.txt; [ $s -eq 0 ]; } \
 && ! grep -q 'warning:' /build.txt \
 && mkdir -p /out && echo "$(($(date +%s) - $(cat /start)))" > /steps && echo "build: $(cat /steps) s" > /out/runs.txt

# Only what the runs read, so that a change to the reports does not run them again.
FROM coverage-build AS coverage-run
ARG SYNAPTIC_TIMEOUT=3600
COPY tests/run_tests.sh tests/cli.sh tests/native.sh tests/coverage_cxx.sh tests/
COPY tests/native/ tests/native/
COPY examples/ examples/
COPY docs/ docs/
COPY README.md ./
ENV CXX=/app/tests/coverage_cxx.sh SYNAPTIC_COVERAGE_DIR=/cov/programs
# The unit tests run beside tests/cli.sh and tests/native.sh, so that the processors their
# last, longest tests leave idle do the rest; each run's time is from its own start.
RUN mkdir -p /cov/programs; t0=$(date +%s); \
    ( sh tests/run_tests.sh build/test_synaptic > /out/test.txt 2>&1; \
      echo "unit tests (tests/run_tests.sh, $(nproc) processes): exit $?, $(($(date +%s) - t0)) s" > /cov/unit.txt ) & \
    sh tests/cli.sh /app/build/synaptic /app/examples > /out/cli.txt 2>&1; \
    echo "tests/cli.sh: exit $?, $(($(date +%s) - t0)) s" > /cov/cli.txt; t1=$(date +%s); \
    SYNAPTIC_TIMEOUT=$SYNAPTIC_TIMEOUT sh tests/native.sh /app/build/synaptic /app/examples /app/docs/language.md /app/tests/native > /out/native.txt 2>&1; \
    echo "tests/native.sh: exit $?, $(($(date +%s) - t1)) s" > /cov/native.txt; \
    wait; \
    cat /cov/unit.txt /cov/cli.txt /cov/native.txt >> /out/runs.txt; \
    echo "$(($(date +%s) - t0))" >> /steps; echo "the three runs, side by side: $(tail -n 1 /steps) s" >> /out/runs.txt; \
    grep -E '^  failed: |^[0-9]+ passed, ' /out/test.txt | tail -n 40; grep -v '^ok ' /out/cli.txt | tail -n 40; grep -v '^ok ' /out/native.txt | tail -n 40; \
    cat /out/runs.txt

# The programs of the website (tests/site.sh), last, as in the test target: a change to site/
# runs only this again.
COPY tests/site.sh tests/
COPY meaning/ meaning/
COPY site/ site/
RUN t=$(date +%s); { sh tests/site.sh /app/build/synaptic /app/site /app/src > /out/site.txt 2>&1; s=$?; }; \
    echo "$(($(date +%s) - t))" >> /steps; echo "tests/site.sh: exit $s, $(tail -n 1 /steps) s" >> /out/runs.txt; \
    grep -v '^ok ' /out/site.txt | tail -n 40

FROM coverage-run AS coverage-report
COPY tests/coverage_report.py tests/coverage_floor.sh tests/coverage-floor.txt tests/
RUN t=$(date +%s) \
 && gcovr --root /app --filter '/app/src/' --filter '/app/include/' -j "$(nproc)" \
      --exclude-noncode-lines --exclude-throw-branches --exclude-unreachable-branches \
      --gcov-ignore-errors=source_not_found --gcov-ignore-errors=no_working_dir_found \
      --json /cov/coverage.json --json-summary /cov/summary.json --txt /out/lines.txt \
      /app/build /cov/programs > /cov/gcovr.txt 2>&1 \
 || { cat /cov/gcovr.txt; exit 1; }; cp /cov/gcovr.txt /out/gcovr.txt; \
 echo "$(($(date +%s) - t))" >> /steps && echo "gcovr: $(tail -n 1 /steps) s" >> /out/runs.txt
RUN t=$(date +%s) \
 && python3 tests/coverage_report.py /cov/coverage.json /cov/summary.json /app /out "$(gcovr --version | head -n 1)" \
 && echo "$(($(date +%s) - t))" >> /steps && echo "reports: $(tail -n 1 /steps) s" >> /out/runs.txt \
 && echo "total (build, runs, gcovr, reports): $(awk '{ s += $1 } END { print s }' /steps) s" >> /out/runs.txt \
 && cat /out/runs.txt >> /out/summary.txt \
 && { sh tests/coverage_floor.sh /out tests/coverage-floor.txt >> /out/summary.txt || true; } \
 && cat /out/summary.txt

FROM scratch AS coverage
COPY --from=coverage-report /out/ /

# --- Emscripten, for the targets dist, wasm and browser ------------------------------------
# Emscripten and Node.js as Ubuntu 24.04 packages them (em++ 3.1.6 on clang 15, node 18.19): 1.4 GB
# installed, in a stage of its own, so that no other target pays for them.
FROM mirror.gcr.io/library/ubuntu:24.04@sha256:b70dd3c4c01054b2d52f59986b17a9b070612a0a8eee1bc8a8dde885bd120e18 AS wasm-toolchain
RUN apt-get update \
 && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends emscripten nodejs \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /app

# A recent Emscripten, as its makers publish it: its libc++ is stricter than the old one about types that are not whole yet, so
# what only one of the two takes is found here (--build-arg WASM_TOOLCHAIN=wasm-toolchain-new).
FROM mirror.gcr.io/emscripten/emsdk:7.0.5@sha256:b65cf3fb6a6737d45401458342164e1e5a1f20b5917bc4dc6c445bae6a0f10c1 AS wasm-toolchain-new
WORKDIR /app

# --- the release build for Linux x86_64 ---------------------------------------------------
# The objects of the g++ Release build, linked again with -static: the binary asks nothing of the system it runs
# on, the C++ library least of all. The unit tests are linked the same way and run again, because the worker
# threads of the actor runtime must work in a static binary too.
# `meaning` for the same tarball, compiled by the compiler of this commit and linked with -static too.
FROM installed AS meaning-static
COPY meaning/src/engine/ engine/
RUN /opt/synaptic/bin/synaptic build engine/main.synaptic -o /meaning --link -static

FROM gcc-tree AS dist-build
RUN cmake -S . -B build -DCMAKE_EXE_LINKER_FLAGS=-static > /dev/null \
 && { cmake --build build -j"$(nproc)" > /link.txt 2>&1; s=$?; cat /link.txt; [ $s -eq 0 ]; } \
 && ! grep -q 'warning:' /link.txt
RUN mkdir -p /out \
 && { build/test_synaptic > /out/static_test.txt 2>&1; s=$?; if [ $s -eq 0 ]; then tail -n 3 /out/static_test.txt; else cat /out/static_test.txt; fi; exit $s; }
# The tarball: what `cmake --install` lays out (bin/synaptic, and the headers and the library `synaptic build`
# compiles against), and the documents, under one directory synaptic-<version>/. The name takes the version from
# the binary itself.
COPY README.md CHANGELOG.md LICENSE ./
COPY grammar/ /release/grammar/
COPY tests/grammar/english.txt /release/grammar/sample.txt
COPY --from=meaning-static /meaning /release/bin/meaning
COPY meaning/README.md /release/meaning/
COPY meaning/docs/earlier-releases.md /release/meaning/docs/
RUN version=$(build/synaptic version | sed 's/^synaptic //') && top=synaptic-$version && tarball=$top-linux-x86_64.tar.gz \
 && cmake --install build --prefix /dist/$top --strip > /dev/null \
 && cp README.md CHANGELOG.md LICENSE /dist/$top/ && cp -r docs /release/grammar /release/meaning /dist/$top/ && cp /release/bin/meaning /dist/$top/bin/ && strip /dist/$top/bin/meaning \
 && mkdir -p /dist/$top/lib/wasm/src && cp tests/wasm_runtime.sh /dist/$top/lib/wasm/make.sh && cp src/*.cpp src/*.hpp build/generated/*.cpp /dist/$top/lib/wasm/src/ \
 && rm /dist/$top/lib/wasm/src/main.cpp \
 && for b in synaptic meaning; do readelf -l -d /dist/$top/bin/$b >> /elf.txt || exit 1; done \
 && ! grep -E 'INTERP|NEEDED' /elf.txt \
 && tar -C /dist --sort=name --owner=0 --group=0 --numeric-owner -I 'gzip -9n' -cf /out/$tarball $top \
 && (cd /out && sha256sum $tarball > $tarball.sha256) \
 && { echo "built on $(. /etc/os-release && echo "$PRETTY_NAME") with $(g++ --version | head -n 1), $(ldd --version | head -n 1)"; \
      for b in synaptic meaning; do echo "bin/$b: $(wc -c < /dist/$top/bin/$b) bytes, linked statically (no program interpreter, no shared library needed)"; done; \
      echo "$tarball: $(wc -c < /out/$tarball) bytes, sha256 $(cut -d' ' -f1 /out/$tarball.sha256)"; \
      tar -tzf /out/$tarball | sed 's/^/  /'; } > /out/dist.txt \
 && cat /out/dist.txt

# Another system, with nothing of the build on it: the tarball is unpacked and used there (tests/dist.sh), first
# as the image comes, with no compiler at all, then with that system's own g++ added and nothing else, for
# `synaptic build`. Last, .github/release.sh is run against a stand-in for gh with the two files
# (tests/release.sh). What is exported has passed all three.
FROM ${DIST_CHECK_IMAGE} AS dist-system

FROM dist-system AS dist-tools
ARG DIST_CHECK_IMAGE
COPY --from=dist-build /out/ /out/
COPY examples/ /check/examples/
COPY tests/dist.sh /check/dist.sh
RUN { { echo "tried on $DIST_CHECK_IMAGE" && sh /check/dist.sh tools /out /check/examples; } > /check/tools.txt 2>&1; s=$?; \
      cat /check/tools.txt >> /out/dist.txt; cat /check/tools.txt; exit $s; }

FROM dist-system AS dist-compiler
RUN apt-get update \
 && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends g++ \
 && rm -rf /var/lib/apt/lists/*

# The same tarball where there is an Emscripten: its WebAssembly runtime is made as the README says, and a program and a library
# are built with it and run.
FROM ${WASM_TOOLCHAIN} AS dist-wasm
COPY --from=dist-build /out/ /out/
COPY examples/ /check/examples/
COPY tests/native/exported/ /check/examples/exported/
COPY tests/dist.sh /check/dist.sh
RUN { sh /check/dist.sh wasm /out /check/examples > /check/wasm.txt 2>&1; s=$?; cat /check/wasm.txt; exit $s; }

FROM dist-compiler AS dist-check
COPY --from=dist-tools /out/ /out/
COPY --from=dist-tools /check/ /check/
RUN { sh /check/dist.sh build /out /check/examples > /check/build.txt 2>&1; s=$?; \
      cat /check/build.txt >> /out/dist.txt; cat /check/build.txt; exit $s; }
COPY --from=dist-wasm /check/wasm.txt /check/wasm.txt
RUN cat /check/wasm.txt >> /out/dist.txt
COPY CMakeLists.txt CHANGELOG.md /check/repository/
COPY include/synaptic/common.hpp /check/repository/include/synaptic/common.hpp
COPY meaning/src/engine/program.synaptic /check/repository/meaning/src/engine/program.synaptic
COPY .github/release.sh /check/repository/.github/release.sh
COPY tests/release.sh /check/release.sh
RUN { sh /check/release.sh /check/repository /out/synaptic-*-linux-x86_64.tar.gz /out/synaptic-*-linux-x86_64.tar.gz.sha256 > /out/release.txt 2>&1; s=$?; \
      cat /out/release.txt; exit $s; }

FROM scratch AS dist
COPY --from=dist-check /out/ /

# --- programs compiled to WebAssembly against the interpreter ---------------------------
# The runtime library compiled for WebAssembly (warnings are errors): what `synaptic build --target wasm`
# links a program with, lib/wasm/libsynaptic.a beside the native library.
FROM ${WASM_TOOLCHAIN} AS wasm-build
COPY include/ include/
COPY src/ src/
COPY --from=cli-build /app/build/generated/ generated/
RUN mkdir -p /wasm \
 && ls src/*.cpp | grep -v '^src/main.cpp$' | xargs -P "$(nproc)" -I{} sh -c \
      'em++ -std=c++20 -O2 -ffp-contract=off -fwasm-exceptions -Wall -Wextra -Wpedantic -Werror -Iinclude -Isrc -c {} -o /wasm/$(basename {} .cpp).o' \
 && em++ -std=c++20 -O2 -ffp-contract=off -fwasm-exceptions -w -Iinclude -c generated/reading.cpp -o /wasm/reading.o \
 && em++ -std=c++20 -O2 -ffp-contract=off -fwasm-exceptions -Wall -Wextra -Wpedantic -Werror -Iinclude -c generated/library.cpp -o /wasm/library.o \
 && emar rcs /wasm/libsynaptic.a /wasm/*.o

FROM ${WASM_TOOLCHAIN} AS wasm-run
ARG SYNAPTIC_SHARD=1/1
COPY --from=installed /opt/synaptic /opt/synaptic
COPY --from=wasm-build /wasm/libsynaptic.a /opt/synaptic/lib/wasm/libsynaptic.a
COPY tests/ tests/
COPY examples/ examples/
COPY docs/ docs/
COPY grammar/en.grammar grammar/en.words grammar/
RUN mkdir -p /out \
 && { { em++ --version | head -n 1; echo "node $(node --version)"; \
        SYNAPTIC_TARGET=wasm SYNAPTIC_SHARD=$SYNAPTIC_SHARD sh tests/native.sh /opt/synaptic/bin/synaptic /app/examples /app/docs/language.md /app/tests/native; } \
        > /out/wasm.txt 2>&1; s=$?; cat /out/wasm.txt; exit $s; }

FROM scratch AS wasm
COPY --from=wasm-run /out/ /

# --- WebAssembly libraries in a browser -------------------------------------------------
# The libraries of tests/native/exported/, built by Emscripten as above, each loaded by a
# page with its JavaScript host (tests/browser.sh), and the page shown by Chromium's headless
# shell as Debian 13 packages it (539 MB with its libraries, against 736 MB for the whole
# browser): it must show what the program's .expected holds.
FROM ${WASM_TOOLCHAIN} AS browser-build
COPY --from=installed /opt/synaptic /opt/synaptic
COPY --from=wasm-build /wasm/libsynaptic.a /opt/synaptic/lib/wasm/libsynaptic.a
COPY tests/ tests/
RUN sh tests/browser.sh build /opt/synaptic/bin/synaptic /app/tests/native/exported /site

FROM ${DIST_CHECK_IMAGE} AS browser-tools
RUN apt-get update \
 && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends chromium-headless-shell busybox \
 && rm -rf /var/lib/apt/lists/*

FROM browser-tools AS browser-run
COPY --from=browser-build /site /site
COPY tests/browser.sh /app/tests/browser.sh
RUN mkdir -p /out && { sh /app/tests/browser.sh run /site > /out/browser.txt 2>&1; s=$?; cat /out/browser.txt; exit $s; }

FROM scratch AS browser
COPY --from=browser-run /out/ /

# --- benchmarks ------------------------------------------------------------------
FROM gcc-tree AS bench-run
RUN mkdir -p /out && { build/test_synaptic --bench --filter=bench > /out/bench.txt 2>&1; s=$?; tail -n 80 /out/bench.txt; exit $s; }

FROM scratch AS bench
COPY --from=bench-run /out/ /

# ===== meaning/: text read into facts, a program of the language ================================
# FineWeb-Edu samples, as the datasets server answers: rows.json (20 documents), large.json (8 long ones) and
# larger.json (6 of 449 to 641 KB). Never downloaded here: `make fineweb-cache` downloads them once into .cache/fineweb, and
# builds pass that directory in place of this stage (`docker build --build-context fineweb=.cache/fineweb ...`; CI restores it
# from the Actions cache). Without them this stage is three empty answers, and the checks that read them say so and pass over
# them.
FROM scratch AS fineweb
COPY <<EOF /rows.json
{}
EOF
COPY <<EOF /large.json
{}
EOF
COPY <<EOF /larger.json
{}
EOF

# The compiler and its native runtime (the stage `installed`), where there are Node.js and Emscripten too.
FROM wasm-toolchain-new AS meaning-toolchain
COPY --from=installed /opt/synaptic /opt/synaptic

# The runtime compiled for WebAssembly as the stage `wasm-build` compiles it, but with vector instructions (-msimd128), which make the
# links between near names in half the time: what the page's library is linked with.
FROM wasm-toolchain-new AS simd-build
COPY include/ include/
COPY src/ src/
COPY --from=cli-build /app/build/generated/ src/
RUN mkdir -p /wasm \
 && ls src/*.cpp | grep -v '^src/main.cpp$' | xargs -P "$(nproc)" -I{} sh -c \
      'em++ -std=c++20 -O2 -msimd128 -ffp-contract=off -fwasm-exceptions -Iinclude -Isrc -c {} -o /wasm/$(basename {} .cpp).o' \
 && emar rcs /wasm/libsynaptic.a /wasm/*.o

# --- what English is read by
# What the reader reads English by, two files of the space's own bytes, loaded as they are (grammar/README.md): Synaptic's grammar, the
# same whatever is read, and the words that fill its patterns, which a store keeps. The page takes them packed, and by the words' SHA-256
# whether it has them.
FROM wasm-toolchain-new AS language
COPY grammar/en.grammar grammar/en.words /
RUN mkdir /packed && for f in en.grammar en.words; do gzip -9 -n -c /$f > /packed/$f.gz; done \
 && sha256sum /en.words | cut -c1-64 > /packed/en.words.sha256

# --- the engine
# The executable reads its grammar from MEANING_GRAMMAR, else from the folder grammar beside it, and en.words beside that.
FROM meaning-toolchain AS engine-build
COPY meaning/src/engine/ src/engine/
# A warning fails the build too: the space's links between near neighbours made and used by no question (W0601) is one.
RUN mkdir -p build && /opt/synaptic/bin/synaptic check --strict src/engine/main.synaptic \
 && /opt/synaptic/bin/synaptic build src/engine/main.synaptic -o build/meaning
COPY --from=language /en.grammar /en.words build/grammar/

FROM scratch AS tools
COPY --from=engine-build /app/build/meaning /
COPY --from=engine-build /app/build/grammar/ /grammar/

# The engine's tests: the modules checked one by one (tests/engine/engine_test.synaptic against its .expected), the executable as a user
# runs it (tests/cli.sh), on the built-in texts and the FineWeb-Edu samples, and everything it goes by found through its one index
# (tests/index_test.mjs, the report in out/index.txt).
FROM engine-build AS engine-test-build
COPY meaning/tests/engine/ tests/engine/
RUN /opt/synaptic/bin/synaptic build tests/engine/engine_test.synaptic -o build/engine_test
FROM engine-test-build AS engine-test-run
COPY meaning/tests/cli.sh meaning/tests/index_test.mjs meaning/tests/part.mjs tests/
COPY meaning/tests/texts/ tests/texts/
COPY --from=fineweb / tests/fineweb/
RUN mkdir -p /out \
 && { build/engine_test > /out/engine_test.txt 2>&1; s=$?; cat /out/engine_test.txt; [ $s -eq 0 ]; } \
 && diff -u tests/engine/engine_test.expected /out/engine_test.txt \
 && { sh tests/cli.sh build/meaning > /out/cli.txt 2>&1; s=$?; cat /out/cli.txt; [ $s -eq 0 ]; } \
 && { node tests/index_test.mjs build/meaning build/grammar tests/texts/world.txt tests/texts/second.txt > /out/index.txt 2>&1; s=$?; cat /out/index.txt; [ $s -eq 0 ]; }
FROM scratch AS meaning
COPY --from=engine-test-run /out/ /

# Which lines of the engine its tests run: the executable, the engine's tests and the library built once more to count them
# (`synaptic build --lines` with a compiler that counts, read by gcov: tests/coverage.mjs), then run on tests/engine, tests/cli.sh and
# the development sentences and the checks of tests/quality. It fails when fewer than 95 of 100 lines of src/engine and of the reader,
# std:reading.…, run; the report is out/coverage.md.
FROM meaning-toolchain AS counted-build
COPY meaning/src/engine/ src/engine/
COPY meaning/tests/engine/ tests/engine/
RUN mkdir -p build /counts/meaning /counts/engine_test /counts/lib \
 && printf '#!/bin/sh\nexec g++ "$@" -O1 --coverage -fprofile-update=atomic -fprofile-abs-path -dumpdir "$COUNTS/"\n' > /counting && chmod +x /counting \
 && printf '%s\n' 'meaning src/engine/main.synaptic' 'engine_test tests/engine/engine_test.synaptic' 'lib --lib src/engine/lib.synaptic' \
    | xargs -P 3 -I{} sh -c 'set -- {}; name=$1; shift; COUNTS=/counts/$name CXX=/counting /opt/synaptic/bin/synaptic build --lines "$@" -o build/$name' \
 && g++ -O1 --coverage -Ibuild tests/engine/lib_test.cpp build/lib.a -o build/lib_test -pthread
FROM counted-build AS counted-run
COPY --from=language /en.grammar /en.words build/grammar/
COPY --from=language /en.grammar /en.words /
COPY meaning/tests/coverage.mjs meaning/tests/cli.sh meaning/tests/part.mjs tests/
COPY meaning/tests/texts/ tests/texts/
COPY meaning/tests/quality/ tests/quality/
COPY --from=fineweb /rows.json /large.json tests/fineweb/
# At once, each program with one thread, as threads that count wait for one another's counts; the checks are read by a grammar file of
# their own, as tests/cli.sh takes the one beside the executable away for a while. The development sentences are read as one text.
RUN mkdir -p /out && printf '#!/bin/sh\n[ "$1" = --threads ] || set -- --threads 1 "$@"\nexec /app/build/meaning "$@"\n' > build/counted \
 && chmod +x build/counted \
 && awk '/^== / { print ""; next } !/^[+~#] /' tests/quality/fineweb.txt > /sentences.txt \
 && printf '%s\n' 'build/engine_test' 'build/lib_test build/grammar/en.grammar build/grammar/en.words tests/texts/world.txt tests/texts/second.txt' 'sh tests/cli.sh build/counted' \
      'env MEANING_GRAMMAR=/en.grammar node tests/quality/score.mjs build/meaning tests/quality --checks' \
      'env MEANING_GRAMMAR=/en.grammar build/counted --repo /sentences put /sentences.txt' \
    | xargs -P 4 -I{} sh -c 'o=$(mktemp); {} > "$o" 2>&1 || { cat "$o"; echo "FAIL {}"; exit 1; }' \
 && node tests/coverage.mjs 95 /out /opt/synaptic/bin/synaptic /counts/meaning /counts/engine_test /counts/lib
FROM scratch AS meaning-coverage
COPY --from=counted-run /out/ /

# The quality gate (tests/quality, see its README.md): the executable measured on three gold sets of FineWeb-Edu sentences, one
# of them read in whole documents (precision and recall of the facts read), and on constructed checks (what is read, what
# follows, what is found), and by the backtest, which writes sentences from facts with the nouns and verbs of WordNet and reads them
# back; as a report in Markdown (/quality.md). It fails when a number falls below tests/quality/baseline.txt or a check fails,
# and every deploy and release waits for it (.github/workflows/ci.yml). WordNet 3.1's database files, which the npm package
# wordnet-db carries unchanged, are pinned by the SHA-256 of its archive.
FROM wasm-toolchain-new AS wordnet
ADD --checksum=sha256:9b93831ae01771d02f360c1ebf3fe415ed2426a31f2201cb0943025c7403e79a \
    https://registry.npmjs.org/wordnet-db/-/wordnet-db-3.1.14.tgz /wordnet.tgz
RUN mkdir -p /wordnet && tar -xzf /wordnet.tgz -C /wordnet --strip-components=2 package/dict
FROM engine-build AS quality-run
COPY meaning/tests/part.mjs tests/
COPY meaning/tests/quality/ tests/quality/
COPY --from=fineweb / tests/fineweb/
COPY --from=wordnet /wordnet/ /wordnet/
RUN mkdir -p /out && { node tests/quality/score.mjs build/meaning tests/quality tests/fineweb/larger.json /wordnet > /out/quality.md; s=$?; cat /out/quality.md; [ $s -eq 0 ]; }
FROM scratch AS quality
COPY --from=quality-run /out/ /

# --- the page
# The engine as a WebAssembly library (`export def` in src/engine/lib.synaptic): meaning-core.js and meaning-core.wasm.
FROM meaning-toolchain AS page-build
COPY --from=simd-build /wasm/libsynaptic.a /opt/synaptic/lib/wasm/libsynaptic.a
COPY meaning/src/engine/ src/engine/
RUN mkdir -p build/wasm && /opt/synaptic/bin/synaptic build --target wasm --lib src/engine/lib.synaptic -o build/wasm/meaning-core

# The library under Node.js through meaning.js, as the page calls it.
FROM page-build AS page-run
COPY --from=language /packed/ build/wasm/
COPY meaning/meaning.js ./
COPY meaning/tests/wasm_test.mjs tests/
COPY meaning/tests/texts/ tests/texts/
RUN mkdir -p /out && { node tests/wasm_test.mjs build/wasm > /out/wasm.txt 2>&1; s=$?; cat /out/wasm.txt; [ $s -eq 0 ]; }
FROM scratch AS meaning-wasm
COPY --from=page-run /out/ /

# The brain that the page brain.html shows, a library too, and what its whole life prints, with which the page compares its own.
FROM meaning-toolchain AS brain-build
COPY --from=simd-build /wasm/libsynaptic.a /opt/synaptic/lib/wasm/libsynaptic.a
COPY examples/brain/ ./
RUN mkdir /brain && /opt/synaptic/bin/synaptic build --target wasm --lib live.synaptic -o /brain/brain && cp brain.expected /brain/

# The website: the pages, and in meaning/ what the page ask.html runs: the engine, its grammar and words, and the samples. The
# style, the script, the icons and the engine have the commit in their address (site/build.synaptic). Beside the pages: one for a wrong
# address, and one where the site before 14.0.0 had its chat, which leads to ask.html.
FROM cli-build AS pages
COPY meaning/ meaning/
COPY site/ site/
ARG BUILD_ID=dev
RUN build/synaptic run site/build.synaptic . /pages "${BUILD_ID}" && mkdir -p /pages/meaning /pages/chat \
 && cp meaning/meaning.js /pages/meaning/ && cp site/404.html /pages/ && cp site/chat.html /pages/chat/index.html

FROM scratch AS website
COPY --from=pages /pages/ /
COPY --from=page-build /app/build/wasm/ /meaning/
COPY --from=brain-build /brain/ /brain/
COPY --from=language /packed/ /meaning/
COPY grammar/wordnet/LICENSE /meaning/LICENSE-WordNet.txt
COPY --from=fineweb /rows.json /large.jso[n] /meaning/fineweb/
