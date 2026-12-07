#!/usr/bin/env bash
#
# mayhem/build.sh — build aubio's fuzz harnesses, their standalone reproducers and the
# functional suite.
#
# aubio's own build is waf (wscript), which needs a waf binary downloaded at build
# time, so this script compiles the library's sources directly, like waf's
# `src/wscript_build` does (every src/**/*.c; optional backends compile to empty TUs
# without their HAVE_* define), against mayhem/include/config.h. That config enables
# exactly aubio's dependency-free configuration: its own WAV reader/writer and the
# bundled ooura FFT. Nothing is fetched, so the build is air-gapped and re-runnable.
#
# Outputs (all under build/, which upstream's .gitignore ignores):
#   build/mayhem-fuzz/libaubio.a   sanitized + coverage-instrumented library
#   build/mayhem-test/libaubio.a   library with normal flags, for the functional suite
#   build/mayhem-test/selftest, build/mayhem-test/tests/test-*   functional suite run by mayhem/test.sh
#   build/mayhem-test/44100Hz_44100f_sine441_stereo.wav   the unit tests' default input
# and /mayhem/fuzz_<name> + /mayhem/fuzz_<name>-standalone for each harness.
set -euo pipefail

[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${STANDALONE_FUZZ_MAIN:=/opt/mayhem/StandaloneFuzzTargetMain.c}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

SRC="${SRC:-/mayhem}"
cd "$SRC"

# UBSan's -fsanitize=function check is relaxed (only that check; ASan and the rest of UBSan stay
# on and halting): aubio dispatches every source/sink backend through function pointers cast
# from the backend's own signature (src/io/source.c, sink.c: `(aubio_source_get_samplerate_t)
# aubio_source_wavread_get_samplerate`), so the check fires on the first call of every input.
SANITIZER_FLAGS="$SANITIZER_FLAGS${SANITIZER_FLAGS:+ -fno-sanitize=function}"

CPPFLAGS="-DHAVE_CONFIG_H -I$SRC/mayhem/include -I$SRC/src"
mapfile -t LIB_SRCS < <(find src -name '*.c' | LC_ALL=C sort)

# build_lib <outdir> <cflags...>: compile every library source into <outdir>/libaubio.a
build_lib() {
  local out="$1"; shift
  mkdir -p "$out/obj"
  rm -f "$out/libaubio.a"
  printf '%s\n' "${LIB_SRCS[@]}" | xargs -P "$MAYHEM_JOBS" -I{} sh -c \
    'o="$0/obj/$(echo "$1" | tr / _).o"; exec "$CC" $2 -c "$1" -o "$o"' \
    "$out" {} "$*"
  ar rcs "$out/libaubio.a" "$out"/obj/*.o
}

# 1) Sanitized, coverage-instrumented library for the fuzz targets.
FUZZ_CFLAGS="$SANITIZER_FLAGS $DEBUG_FLAGS -O1 -fsanitize=fuzzer-no-link $CPPFLAGS"
build_lib build/mayhem-fuzz "$FUZZ_CFLAGS"

# 2) Harnesses: libFuzzer binary + standalone reproducer each, LSan off by default.
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.cc -o build/mayhem-fuzz/lsan_off.o
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o build/mayhem-fuzz/standalone_main.o
for h in tempo notes pitch onset mfcc source_io; do
  $CC $FUZZ_CFLAGS -c "mayhem/harnesses/fuzz_$h.c" -o "build/mayhem-fuzz/fuzz_$h.o"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "build/mayhem-fuzz/fuzz_$h.o" \
    build/mayhem-fuzz/lsan_off.o build/mayhem-fuzz/libaubio.a -lm -o "$SRC/fuzz_$h"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS build/mayhem-fuzz/standalone_main.o "build/mayhem-fuzz/fuzz_$h.o" \
    build/mayhem-fuzz/lsan_off.o build/mayhem-fuzz/libaubio.a -lm -o "$SRC/fuzz_$h-standalone"
done

# 3) Functional suite with normal flags: every upstream unit test (tests/src/**/test-*.c, the
#    set tests/wscript_build globs) compiled the way waf does — -DAUBIO_UNSTABLE_API=1 and
#    AUBIO_TESTS_SOURCE pointing at the 1 s 441 Hz stereo WAV that upstream's
#    tests/create_tests_source.py generates (stdlib only) — plus the known-answer checks in
#    mayhem/selftest.c.
TEST_CFLAGS="-O2 $COVERAGE_FLAGS $CPPFLAGS"
build_lib build/mayhem-test "$TEST_CFLAGS"
TEST_WAV="$SRC/build/mayhem-test/44100Hz_44100f_sine441_stereo.wav"
python3 -I tests/create_tests_source.py "$TEST_WAV"
mkdir -p build/mayhem-test/tests
mapfile -t TEST_SRCS < <(find tests/src -name 'test-*.c' | LC_ALL=C sort)
printf '%s\n' "${TEST_SRCS[@]}" | xargs -P "$MAYHEM_JOBS" -I{} sh -c \
  'exec "$CC" $1 -I"$2/tests" -DAUBIO_UNSTABLE_API=1 -DAUBIO_TESTS_SOURCE="$3" "$0" \
     "$2/build/mayhem-test/libaubio.a" -lm $4 -o "$2/build/mayhem-test/tests/$(basename "$0" .c)"' \
  {} "$TEST_CFLAGS" "$SRC" "$TEST_WAV" "$COVERAGE_FLAGS"
$CC $TEST_CFLAGS mayhem/selftest.c build/mayhem-test/libaubio.a -lm $COVERAGE_FLAGS \
  -o build/mayhem-test/selftest
