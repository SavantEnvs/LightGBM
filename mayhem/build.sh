#!/usr/bin/env bash
# Builds LightGBM's fuzz harnesses (libFuzzer + standalone reproducers) against a sanitized static
# lib_lightgbm, and, with normal flags for mayhem/test.sh, the upstream C++ test suite (testlightgbm)
# and the shared lib_lightgbm.so that upstream's C API pytest suite (tests/c_api_test) loads.
# Re-runnable and offline: googletest and the pytest deps come from /opt/toolchains/deps.
# No CMAKE_BUILD_TYPE (as upstream's own build): upstream adds -O3 itself, and Release would only add
# -DNDEBUG, hiding the Eigen/yamc assert()s.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${STANDALONE_FUZZ_MAIN:=/opt/mayhem/StandaloneFuzzTargetMain.c}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS
cd "$SRC"

GTEST_SRC=/opt/toolchains/deps/googletest-1.14.0/src
COMMON_CMAKE=(-G Ninja -DUSE_OPENMP=OFF -DINSTALL_HEADERS=OFF
              -DFETCHCONTENT_FULLY_DISCONNECTED=ON -DFETCHCONTENT_SOURCE_DIR_GOOGLETEST="$GTEST_SRC")

# 1) Upstream test suites, normal flags. CMake writes testlightgbm and lib_lightgbm.so (the shared
#    _lightgbm target, loaded by tests/c_api_test via ctypes) into the source root (both gitignored).
cmake -S . -B build/mayhem-tests "${COMMON_CMAKE[@]}" -DBUILD_CPP_TEST=ON -DBUILD_CLI=OFF \
      -DCMAKE_C_FLAGS="$COVERAGE_FLAGS" -DCMAKE_CXX_FLAGS="$COVERAGE_FLAGS" -DCMAKE_EXE_LINKER_FLAGS="$COVERAGE_FLAGS"
cmake --build build/mayhem-tests -j"$MAYHEM_JOBS" --target testlightgbm _lightgbm
[ -f lib_lightgbm.so ] || { echo "lib_lightgbm.so not built" >&2; exit 1; }
mkdir -p build/mayhem-out
cp -f testlightgbm build/mayhem-out/testlightgbm

# 2) Sanitized static library (the fuzzed code itself is instrumented + coverage-traced).
FUZZ_CFLAGS="$SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link"
[ -n "$SANITIZER_FLAGS" ] || FUZZ_CFLAGS="$DEBUG_FLAGS -fsanitize=fuzzer-no-link"
cmake -S . -B build/mayhem-fuzz "${COMMON_CMAKE[@]}" -DBUILD_STATIC_LIB=ON -DBUILD_CLI=ON -DBUILD_CPP_TEST=OFF \
      -DCMAKE_C_FLAGS="$FUZZ_CFLAGS" -DCMAKE_CXX_FLAGS="$FUZZ_CFLAGS"
cmake --build build/mayhem-fuzz -j"$MAYHEM_JOBS" --target _lightgbm nanoarrow_static lightgbm
# The CLI's Application class (not its main()) is linked into the continued-training harness.
APP_O=build/mayhem-fuzz/CMakeFiles/lightgbm.dir/src/application/application.cpp.o
[ -f "$APP_O" ] || { echo "$APP_O not found" >&2; exit 1; }
cp -f lib_lightgbm.a build/mayhem-fuzz/lib_lightgbm.a
NANOARROW_A=$(find build/mayhem-fuzz -name 'libnanoarrow_static.a' -o -name 'libnanoarrow.a' | head -1)
[ -n "$NANOARROW_A" ] || { echo "nanoarrow static lib not found" >&2; exit 1; }

# 3) Harnesses: libFuzzer binary + standalone reproducer each, LSan off at build time.
H=mayhem/harnesses
OBJ=build/mayhem-fuzz/harness-obj
mkdir -p "$OBJ"
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.cc -o "$OBJ/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OBJ/standalone_main.o"
LIBS=(build/mayhem-fuzz/lib_lightgbm.a "$NANOARROW_A" -lpthread -lm)
# Same defines/includes as upstream's own objects (needed by harnesses using internal headers).
HFLAGS=(-std=c++17 -DEIGEN_DONT_PARALLELIZE -DEIGEN_MPL2_ONLY -DMM_MALLOC -DMM_PREFETCH -DUSE_SOCKET
        -Iinclude -Iexternal_libs/eigen -Iexternal_libs/fast_double_parser/include -Iexternal_libs/fmt/include -I"$H")
for src in "$H"/fuzz_*.cc; do
  name=$(basename "$src" .cc)
  extra=()
  [ "$name" = fuzz_model_continue_train ] && extra=("$APP_O")
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link "${HFLAGS[@]}" -c "$src" -o "$OBJ/$name.o"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$OBJ/$name.o" "${extra[@]}" "$OBJ/lsan_off.o" "${LIBS[@]}" -o "/mayhem/$name"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS "$OBJ/$name.o" "${extra[@]}" "$OBJ/standalone_main.o" "$OBJ/lsan_off.o" "${LIBS[@]}" -o "/mayhem/$name-standalone"
done
echo "built: $(ls /mayhem/fuzz_* | tr '\n' ' ')"
