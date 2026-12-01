#!/usr/bin/env bash
# mayhem/build.sh — build primesieve's fuzz harnesses (sanitized) and its own
# test suite + CLI (normal flags). Re-runnable and offline: the only
# dependency is pthreads.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
: "${STANDALONE_FUZZ_MAIN:=/opt/mayhem/StandaloneFuzzTargetMain.c}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"

# 1) Sanitized static libprimesieve. -DENABLE_ASSERT turns on upstream's
#    internal ASSERT()s (what its Debug build does); WITH_MULTIARCH=OFF keeps
#    the portable code path so results don't depend on the host's AVX512.
#    -fsanitize=fuzzer-no-link instruments the library for coverage.
FUZZ_CXXFLAGS="$SANITIZER_FLAGS -fsanitize=fuzzer-no-link -O2 $DEBUG_FLAGS -DENABLE_ASSERT"
cmake -S . -B build-fuzz -G Ninja \
  -DCMAKE_BUILD_TYPE=None \
  -DBUILD_PRIMESIEVE=OFF -DBUILD_SHARED_LIBS=OFF -DBUILD_STATIC_LIBS=ON \
  -DBUILD_TESTS=OFF -DWITH_MULTIARCH=OFF \
  -DCMAKE_C_FLAGS="$FUZZ_CXXFLAGS" -DCMAKE_CXX_FLAGS="$FUZZ_CXXFLAGS"
cmake --build build-fuzz -j"$MAYHEM_JOBS"
LIB="$SRC/build-fuzz/libprimesieve.a"

# 2) Harnesses: libFuzzer binary + standalone reproducer for each.
HFLAGS="$SANITIZER_FLAGS -O1 $DEBUG_FLAGS -std=c++17 -I$SRC/include -I$SRC/src -I$SRC/src/app -DENABLE_ASSERT"
mkdir -p build-fuzz/harness
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.cc -o build-fuzz/harness/lsan_off.o
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o build-fuzz/harness/standalone_main.o
for h in fuzz_cmdoptions fuzz_calculator fuzz_iterator fuzz_api; do
  extra=()
  # The CLI target links upstream's option parser (not main.cpp/help.cpp).
  [ "$h" = fuzz_cmdoptions ] && extra=("$SRC/src/app/CmdOptions.cpp")
  $CXX $HFLAGS -fsanitize=fuzzer-no-link -c "mayhem/harnesses/$h.cpp" -o "build-fuzz/harness/$h.o"
  objs=("build-fuzz/harness/$h.o")
  if [ ${#extra[@]} -gt 0 ]; then
    $CXX $HFLAGS -fsanitize=fuzzer-no-link -c "${extra[0]}" -o build-fuzz/harness/CmdOptions.o
    objs+=(build-fuzz/harness/CmdOptions.o)
  fi
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "${objs[@]}" build-fuzz/harness/lsan_off.o \
    "$LIB" -lpthread -o "/mayhem/$h"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS "${objs[@]}" build-fuzz/harness/standalone_main.o \
    build-fuzz/harness/lsan_off.o "$LIB" -lpthread -o "/mayhem/$h-standalone"
done

# 3) Upstream's test suite + CLI with the project's normal (Release) flags,
#    for mayhem/test.sh.
cmake -S . -B build-tests -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=ON -DBUILD_PRIMESIEVE=ON \
  -DBUILD_SHARED_LIBS=OFF -DBUILD_STATIC_LIBS=ON \
  -DCMAKE_C_FLAGS="$COVERAGE_FLAGS" -DCMAKE_CXX_FLAGS="$COVERAGE_FLAGS" \
  -DCMAKE_EXE_LINKER_FLAGS="$COVERAGE_FLAGS"
cmake --build build-tests -j"$MAYHEM_JOBS"
