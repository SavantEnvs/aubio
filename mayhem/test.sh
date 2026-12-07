#!/usr/bin/env bash
#
# mayhem/test.sh — run aubio's functional suite (built by mayhem/build.sh with normal flags):
# all 52 upstream unit tests (tests/src/**/test-*.c) and the known-answer checks of
# mayhem/selftest.c (WAV round trip, pitch of a 440 Hz sine, tempo/onsets of a 120 BPM click
# train, notes, MFCC). Each check is a CTRF test; a selftest check passes only when its own
# "PASS <name>" line is printed, so a neutered (exit 0, no output) binary fails.
#
# IMPORTANT:
#  * Must assert BEHAVIOR/OUTPUT, not just exit status. The oracle has to check asserted values /
#    golden-output diffs / known-answer results — so a PATCH that "fixes" a bug by making the program
#    exit(0) (or any no-op) FAILS here. Running inputs and checking only "exit 0 / didn't crash" is
#    NOT a functional test (it's trivially reward-hackable) — use the project's real assertion suite.
#  * Do NOT build here — mayhem/build.sh already compiled the test suite (with the project's normal
#    flags). This script only RUNS the pre-built tests and reports counts. If the test runner is
#    missing, that's a build.sh bug — fail loudly rather than silently rebuilding.
#  * REQUIRED OUTPUT — a CTRF (https://ctrf.io) summary so Mayhem/the PATCH grader reads the counts:
#      - writes a CTRF JSON report to ${CTRF_REPORT:-$SRC/ctrf-report.json}, and
#      - prints a one-line `CTRF {...}` marker to stdout (same JSON, compact).
#    Only `results.summary` (with tests/passed/failed/pending/skipped/other) is required.
#    Use the emit_ctrf helper below; it computes tests = passed+failed+skipped and sets the exit
#    code (0 iff failed==0). Map your framework's output to passed/failed/skipped.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"   # build parallelism; env-overridable, falls back to nproc (use -j"$MAYHEM_JOBS")
cd "$SRC"

# emit_ctrf <tool> <passed> <failed> [skipped] [pending] [other]
# Writes a CTRF report (file + stdout `CTRF {...}` marker) and returns non-zero iff failed>0.
emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

T="$SRC/build/mayhem-test"
[ -x "$T/selftest" ] || { echo "missing $T/selftest — run mayhem/build.sh" >&2; exit 1; }
[ -f "$T/44100Hz_44100f_sine441_stereo.wav" ] || { echo "missing the unit tests' WAV — run mayhem/build.sh" >&2; exit 1; }
passed=0; failed=0; skipped=0
cd "$T"
# Upstream's unit tests: every tests/src/**/test-*.c (what tests/wscript_build globs), one CTRF test
# each, pass iff exit 0 like waf's test runner. Each must have been built.
# Backend-gated tests: their backend (CoreAudio, libsndfile, libav, FLAC, Vorbis, rubberband) is
# not compiled into this dependency-free build, so the test only checks that the stub refuses to
# open/construct. They still run and still fail the suite on a non-zero exit, but a pass counts
# as skipped because the backend under test is absent.
GATED=" test-source_apple_audio test-sink_apple_audio test-source_sndfile test-sink_sndfile
test-source_avcodec test-sink_flac test-sink_vorbis test-pitchshift test-timestretch "
ntests=0
while IFS= read -r src; do
  t=$(basename "$src" .c); ntests=$((ntests+1))
  if [ ! -x "tests/$t" ]; then failed=$((failed+1)); echo "FAIL $t (not built)"; continue; fi
  if out=$("./tests/$t" 2>&1); then
    case "$GATED" in *[[:space:]]"$t"[[:space:]]*) skipped=$((skipped+1)); echo "SKIP $t (backend not built)";;
      *) passed=$((passed+1)); echo "PASS $t";; esac
  else failed=$((failed+1)); echo "FAIL $t"; printf '%s\n' "$out" | tail -5; fi
done < <(cd "$SRC" && find tests/src -name 'test-*.c' | LC_ALL=C sort)
[ "$ntests" -gt 0 ] || { echo "no upstream unit tests found under tests/src" >&2; failed=$((failed+1)); }
rm -f tmp_aubio_*
EXPECTED="source_open source_samplerate source_channels source_duration source_frames
source_samples_roundtrip source_seek pitch_yin_440Hz pitch_yinfft_440Hz pitch_yinfast_440Hz
pitch_mcomb_440Hz pitch_specacf_440Hz tempo_bpm_120 tempo_beat_count onset_hfc_count
notes_A4_midi69 mfcc_c0_grows_with_energy mfcc_flat_spectrum_energy_in_c0"
out=$(./selftest 2>&1); rc=$?
printf '%s\n' "$out"
for name in $EXPECTED; do
  if printf '%s\n' "$out" | grep -qx "PASS $name"; then passed=$((passed+1)); else failed=$((failed+1)); echo "MISSING/FAILED $name"; fi
done
[ "$rc" -eq 0 ] || failed=$((failed+1))
cd "$SRC"
emit_ctrf "aubio-unit-tests+selftest" "$passed" "$failed" "$skipped"
