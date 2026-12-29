#!/usr/bin/env bash
#
# mayhem/build.sh — build coreHTTP + llhttp with the fuzz flags, the four fuzz harnesses (and their
# -standalone reproducers), and the known-answer self-test (normal flags) that test.sh runs.
# llhttp comes from /opt/toolchains/deps/llhttp-9.3.1/src (the submodule is empty in the checkout).
set -euo pipefail

[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

SRC="${SRC:-/mayhem}"
cd "$SRC"

LLHTTP=/opt/toolchains/deps/llhttp-9.3.1/src
INC=(-I"$SRC/mayhem" -I"$SRC/source/include" -I"$SRC/source/interface" -I"$LLHTTP/include")
LIBSRC=("$SRC/source/core_http_client.c" "$LLHTTP/src/api.c" "$LLHTTP/src/http.c" "$LLHTTP/src/llhttp.c")
B="$SRC/build"
rm -rf "$B"
mkdir -p "$B/fuzz" "$B/test"

# 1) The library (+ llhttp, the parser being fuzzed) with sanitizers, SanCov and DWARF 3.
for f in "${LIBSRC[@]}"; do
  $CC $SANITIZER_FLAGS -fsanitize=fuzzer-no-link $DEBUG_FLAGS -O1 "${INC[@]}" -c "$f" -o "$B/fuzz/$(basename "$f" .c).o"
done
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.cc" -o "$B/fuzz/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$B/fuzz/standalone_main.o"

# 2) Harnesses: fuzzer binary + standalone reproducer.
for t in fuzz_response fuzz_readheader fuzz_request_headers fuzz_send; do
  $CC $SANITIZER_FLAGS -fsanitize=fuzzer-no-link $DEBUG_FLAGS -O1 "${INC[@]}" -c "$SRC/mayhem/$t.c" -o "$B/fuzz/$t.o"
  $CC $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$B/fuzz/$t.o" "$B"/fuzz/{core_http_client,api,http,llhttp,lsan_off}.o -o "$SRC/$t"
  $CC $SANITIZER_FLAGS $DEBUG_FLAGS "$B/fuzz/$t.o" "$B/fuzz/standalone_main.o" "$B"/fuzz/{core_http_client,api,http,llhttp,lsan_off}.o -o "$SRC/$t-standalone"
done

# 3b) Upstream's CMock/Unity unit tests (test/unit-test), normal flags, built here so test.sh only runs
# them. The submodule dirs are empty in the checkout: fill them from the pinned copies in
# /opt/toolchains/deps (llhttp's include/ is what the tests mock; CMock is what generates the mocks).
# CMake takes the compiler from $CC; gcc, since the project's test config links -lgcov.
mkdir -p "$SRC/test/unit-test/CMock" "$SRC/source/dependency/3rdparty/llhttp"
cp -a /opt/toolchains/deps/cmock/src/. "$SRC/test/unit-test/CMock/"
cp -a "$LLHTTP/." "$SRC/source/dependency/3rdparty/llhttp/"
mkdir -p "$B/unit"
( cd "$B/unit" && CC=gcc cmake "$SRC/test" -DBUILD_CLONE_SUBMODULES=OFF -DUNITTEST=ON -DCMAKE_BUILD_TYPE=Debug >cmake.log 2>&1 \
  && make -j"$MAYHEM_JOBS" core_http_utest core_http_send_utest >make.log 2>&1 ) \
  || { tail -50 "$B"/unit/*.log >&2; exit 1; }

# 3a) Self-test with the project's NORMAL flags (no sanitizers, no -gdwarf-3).
$CC -O2 $COVERAGE_FLAGS "${INC[@]}" "${LIBSRC[@]}" "$SRC/mayhem/selftest.c" -o "$B/corehttp_selftest"
