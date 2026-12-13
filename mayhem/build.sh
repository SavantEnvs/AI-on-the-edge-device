#!/usr/bin/env bash
#
# mayhem/build.sh: build the AI-on-the-edge-device fuzz harnesses and the host self-test.
#
# Upstream is ESP32 firmware (ESP-IDF/PlatformIO) with no host build. The harnesses compile the
# upstream C/C++ sources they fuzz UNMODIFIED, against mayhem/shim/: a small set of stand-in
# ESP-IDF headers (esp_log, FreeRTOS, esp_http_server, sdmmc, ...) and their host
# implementations (mayhem/shim/esp_stubs.cpp). Objects go to mayhem/out/ (gitignored).
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
C="$SRC/code"
M="$SRC/mayhem"
OUT="$M/out"
mkdir -p "$OUT/fuzz" "$OUT/test"

DEFS="-DBOARD_ESP32CAM_AITHINKER"
# stb (upstream's code/components/stb submodule, pinned to the same commit) is baked into the
# image by mayhem/Dockerfile. Upstream includes it as "../stb/stb_image.h", which resolves through
# $STB_DIR/include/../stb -> $STB_DIR/src.
: "${STB_DIR:=/opt/toolchains/deps/stb-5736b15f}"
INC="-I$M/shim/include -I$C/include -I$STB_DIR/include"
for d in "$C"/components/jomjol_* "$C/components/openmetrics" "$C/components/jomjol_fileserver_ota/miniz"; do
  INC="$INC -I$d"
done
CXXSTD="-std=gnu++17"

# Upstream sources under test (compiled as-is) + the ESP-IDF shim.
LIB_CXX=(
  "$C/components/jomjol_helper/Helper.cpp"
  "$C/components/jomjol_logfile/ClassLogFile.cpp"
  "$C/components/jomjol_configfile/configFile.cpp"
  "$C/components/jomjol_wlan/read_wlanini.cpp"
  "$C/components/jomjol_fileserver_ota/server_help.cpp"
  "$C/components/jomjol_helper/psram.cpp"
  "$C/components/jomjol_image_proc/CImageBasis.cpp"
  "$C/components/jomjol_image_proc/CRotateImage.cpp"
  "$C/components/jomjol_image_proc/make_stb.cpp"
  "$C/components/openmetrics/openmetrics.cpp"
  "$M/shim/esp_stubs.cpp"
)
LIB_C=("$C/components/jomjol_fileserver_ota/miniz/miniz.c")
HARNESSES=(fuzz_wlanini fuzz_unzip fuzz_configfile fuzz_image)

# compile_lib <outdir> <cflags...>: objects for every library source into <outdir>.
compile_lib() {
  local od="$1"; shift
  local pids=() f o
  for f in "${LIB_CXX[@]}"; do
    o="$od/$(basename "$f").o"
    local extra=()
    # Helper.cpp trim() indexes istring[length()-1] on an empty std::string. The string is always
    # in its inline (SSO) buffer then, so the read stays inside the object, but UBSan's
    # pointer-overflow check fires on nearly every input of every target (any blank/NUL line).
    # Relax only that one check, only on this file; ASan and the rest of UBSan stay on.
    # make_stb.cpp is the stb implementation TU (third-party); stb_image_write's JPEG encoder
    # left-shifts negative DCT values by design (stbiw__jpg_writeBits), which UBSan's shift-base
    # check reports on every image. Relax only that check, only there.
    case "$f" in
      */Helper.cpp) [[ "$*" == *-fsanitize=* ]] && extra=(-fno-sanitize=pointer-overflow) ;;
      */make_stb.cpp) [[ "$*" == *-fsanitize=* ]] && extra=(-fno-sanitize=shift-base) ;;
    esac
    $CXX $CXXSTD $DEFS $INC "$@" "${extra[@]}" -c "$f" -o "$o" & pids+=($!)
  done
  for f in "${LIB_C[@]}"; do
    o="$od/$(basename "$f").o"
    $CC $DEFS $INC "$@" -c "$f" -o "$o" & pids+=($!)
  done
  local p; for p in "${pids[@]}"; do wait "$p"; done
}

# 1) Sanitized + instrumented library and harnesses (DWARF 3).
FUZZ_FLAGS="$SANITIZER_FLAGS $DEBUG_FLAGS -O1 -fsanitize=fuzzer-no-link"
# shellcheck disable=SC2086
compile_lib "$OUT/fuzz" $FUZZ_FLAGS
# shellcheck disable=SC2086
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$M/lsan_off.cc" -o "$OUT/fuzz/lsan_off.o"
# shellcheck disable=SC2086
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/fuzz/standalone_main.o"
# Path-traversal oracle (mayhem/harnesses/fs_guard.h): copies of the upstream objects whose libc
# file calls go to fs_guard_* instead. Only fuzz_unzip and the self-test link these copies, so the
# guard never sees libFuzzer's or the sanitizers' own file I/O.
GUARD_SYMS=(fopen fopen64 freopen freopen64 remove unlink rename mkdir)
guard_objs() {
  local od="$1" o args=()
  local s; for s in "${GUARD_SYMS[@]}"; do args+=(--redefine-sym "$s=fs_guard_$s"); done
  mkdir -p "$od/guarded"
  for o in "$od"/*.cpp.o "$od"/*.c.o; do
    [[ "$o" == */esp_stubs.cpp.o ]] && continue
    objcopy "${args[@]}" "$o" "$od/guarded/$(basename "$o")"
  done
}
guard_objs "$OUT/fuzz"
# shellcheck disable=SC2086
$CXX $CXXSTD $DEFS $INC $SANITIZER_FLAGS $DEBUG_FLAGS -O1 -c "$M/harnesses/fs_guard.cpp" -o "$OUT/fuzz/fs_guard.o"

LIBOBJS=("$OUT"/fuzz/*.cpp.o "$OUT"/fuzz/*.c.o "$OUT/fuzz/lsan_off.o")
GUARDED_LIBOBJS=("$OUT"/fuzz/guarded/*.o "$OUT/fuzz/esp_stubs.cpp.o" "$OUT/fuzz/fs_guard.o" "$OUT/fuzz/lsan_off.o")
for h in "${HARNESSES[@]}"; do
  objs=("${LIBOBJS[@]}")
  [ "$h" = fuzz_unzip ] && objs=("${GUARDED_LIBOBJS[@]}")
  # shellcheck disable=SC2086
  $CXX $CXXSTD $DEFS $INC $FUZZ_FLAGS -c "$M/harnesses/$h.cpp" -o "$OUT/fuzz/$h.o"
  # shellcheck disable=SC2086
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$OUT/fuzz/$h.o" "${objs[@]}" -o "$SRC/$h"
  # shellcheck disable=SC2086
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS "$OUT/fuzz/$h.o" "$OUT/fuzz/standalone_main.o" "${objs[@]}" -o "$SRC/$h-standalone"
done

# 2) Self-test (functional oracle) with normal flags, no sanitizers.
# shellcheck disable=SC2086
compile_lib "$OUT/test" -O1 $COVERAGE_FLAGS
guard_objs "$OUT/test"
# shellcheck disable=SC2086
$CXX $CXXSTD $DEFS $INC -I"$M/harnesses" -O1 $COVERAGE_FLAGS "$M/tests/selftest.cpp" "$M/harnesses/fs_guard.cpp" \
  "$OUT"/test/guarded/*.o "$OUT/test/esp_stubs.cpp.o" -o "$OUT/selftest"
# Upstream's own host-portable Unity test (code/test/components/openmetrics), unmodified, against a
# minimal Unity stand-in (mayhem/tests/unity/unity.h). See mayhem/tests/upstream_unity.cpp.
# shellcheck disable=SC2086
$CXX $CXXSTD $DEFS -I"$M/tests/unity" -I"$C/test" $INC -O1 $COVERAGE_FLAGS "$M/tests/upstream_unity.cpp" \
  "$OUT"/test/*.cpp.o "$OUT"/test/*.c.o -o "$OUT/upstream_unity"
echo "build.sh: done"
