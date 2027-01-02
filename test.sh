#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
# Arduino CLI may clean build/ during firmware compilation.
mkdir -p host-build host-build/logs

# Determine bounded concurrency (override via TEST_JOBS=N). Cap at 6 to keep ASan peak RAM gentle.
DEFAULT_JOBS="$(nproc 2>/dev/null || echo 4)"
if [ "$DEFAULT_JOBS" -gt 6 ]; then DEFAULT_JOBS=6; fi
MAX_JOBS="${TEST_JOBS:-$DEFAULT_JOBS}"
if [ "$MAX_JOBS" -lt 1 ]; then MAX_JOBS=1; fi

# Section 11.2: Compile shared src/scene.cpp freshly once per optimization profile (in parallel!)
# Guarantees zero stale object files after header edits while cutting redundant scene.cpp builds.
c++ -std=c++17 -Wall -Wextra -fsanitize=address,undefined -c src/scene.cpp -o host-build/scene_o0_asan.o &
pid_o0=$!
c++ -std=c++17 -O1 -Wall -Wextra -fsanitize=address,undefined -c src/scene.cpp -o host-build/scene_o1_asan.o &
pid_o1=$!
c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined -c src/scene.cpp -o host-build/scene_o2_asan.o &
pid_o2=$!
wait "$pid_o0" "$pid_o1" "$pid_o2"

SDL_FLAGS="$(pkg-config --cflags --libs sdl2)"

declare -a NAMES=()
declare -a CMDS=()

add_suite() {
  NAMES+=("$1")
  CMDS+=("$2")
}

# Core scene + v43.9 Reliability, Fault-Injection & Stress Suites (ASan + UBSan)
add_suite "scene_test" "c++ -std=c++17 -Wall -Wextra -fsanitize=address,undefined host-build/scene_o0_asan.o tests/scene_test.cpp -o host-build/scene_test && env -u LD_PRELOAD ./host-build/scene_test"
add_suite "storage_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined tests/storage_test.cpp -o host-build/storage_test && env -u LD_PRELOAD ./host-build/storage_test"
add_suite "gallery_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined tests/gallery_test.cpp -o host-build/gallery_test && env -u LD_PRELOAD ./host-build/gallery_test"
add_suite "audio_upload_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined tests/audio_upload_test.cpp -o host-build/audio_upload_test && env -u LD_PRELOAD ./host-build/audio_upload_test"
add_suite "sleep_policy_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined tests/sleep_policy_test.cpp -o host-build/sleep_policy_test && env -u LD_PRELOAD ./host-build/sleep_policy_test"
add_suite "time_wrap_test" "c++ -std=c++17 -O1 -Wall -Wextra -fsanitize=address,undefined host-build/scene_o1_asan.o tests/time_wrap_test.cpp -o host-build/time_wrap_test && env -u LD_PRELOAD ./host-build/time_wrap_test"
add_suite "persistence_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined tests/persistence_test.cpp -o host-build/persistence_test && env -u LD_PRELOAD ./host-build/persistence_test"

# v43.9.1 Transaction Recovery, Fault-Injection & Storage Permission Suites (ASan + UBSan)
add_suite "recovery_regression_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined tests/recovery_regression_test.cpp -o host-build/recovery_regression_test && env -u LD_PRELOAD ./host-build/recovery_regression_test"
add_suite "transaction_recovery_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined tests/transaction_recovery_test.cpp -o host-build/transaction_recovery_test && env -u LD_PRELOAD ./host-build/transaction_recovery_test"
add_suite "storage_permissions_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined tests/storage_permissions_test.cpp -o host-build/storage_permissions_test && env -u LD_PRELOAD ./host-build/storage_permissions_test"

# v43.9.2 Production FS Semantics, Cross-Module Integration & Recovery Lifecycle Suites (ASan + UBSan)
add_suite "production_fs_semantics_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined tests/production_fs_semantics_test.cpp -o host-build/production_fs_semantics_test && env -u LD_PRELOAD ./host-build/production_fs_semantics_test"
add_suite "storage_integration_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined tests/storage_integration_test.cpp -o host-build/storage_integration_test && env -u LD_PRELOAD ./host-build/storage_integration_test"
add_suite "recovery_lifecycle_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined tests/recovery_lifecycle_test.cpp -o host-build/recovery_lifecycle_test && env -u LD_PRELOAD ./host-build/recovery_lifecycle_test"

# v43.9.3 Gallery Identity, Delete Anti-Resurrection, Closed-Loop Recovery & Live Audio Diagnostics (ASan + UBSan)
add_suite "gallery_identity_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined tests/gallery_identity_test.cpp -o host-build/gallery_identity_test && env -u LD_PRELOAD ./host-build/gallery_identity_test"
add_suite "gallery_delete_recovery_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined tests/gallery_delete_recovery_test.cpp -o host-build/gallery_delete_recovery_test && env -u LD_PRELOAD ./host-build/gallery_delete_recovery_test"
add_suite "gallery_orphan_recovery_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined tests/gallery_orphan_recovery_test.cpp -o host-build/gallery_orphan_recovery_test && env -u LD_PRELOAD ./host-build/gallery_orphan_recovery_test"
add_suite "audio_diagnostics_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined tests/audio_diagnostics_test.cpp -o host-build/audio_diagnostics_test && env -u LD_PRELOAD ./host-build/audio_diagnostics_test"
add_suite "v4392_regression_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined tests/v4392_regression_test.cpp -o host-build/v4392_regression_test && env -u LD_PRELOAD ./host-build/v4392_regression_test"

# Underwater Park Rounds 1-6 + IMU/RTC/Bubble-Cat/Web Flasher/SDL2 Smoke + Rounds 7-9
add_suite "park_test" "c++ -std=c++17 -Wall -Wextra -fsanitize=address,undefined host-build/scene_o0_asan.o tests/park_test.cpp -o host-build/park_test && env -u LD_PRELOAD ./host-build/park_test"
add_suite "park_round2_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined host-build/scene_o2_asan.o tests/park_round2_test.cpp -o host-build/park_round2_test && env -u LD_PRELOAD ./host-build/park_round2_test"
add_suite "park_round3_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined host-build/scene_o2_asan.o tests/park_round3_test.cpp -o host-build/park_round3_test && env -u LD_PRELOAD ./host-build/park_round3_test"
add_suite "park_round4_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined -Isimulator host-build/scene_o2_asan.o tests/park_round4_test.cpp $SDL_FLAGS -o host-build/park_round4_test && SDL_VIDEODRIVER=dummy env -u LD_PRELOAD ./host-build/park_round4_test"
add_suite "imu_recovery_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined host-build/scene_o2_asan.o tests/imu_recovery_test.cpp -o host-build/imu_recovery_test && env -u LD_PRELOAD ./host-build/imu_recovery_test"
add_suite "park_round5_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined host-build/scene_o2_asan.o tests/park_round5_test.cpp -o host-build/park_round5_test && env -u LD_PRELOAD ./host-build/park_round5_test"
add_suite "park_round6_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined host-build/scene_o2_asan.o tests/park_round6_test.cpp -o host-build/park_round6_test && env -u LD_PRELOAD ./host-build/park_round6_test"
add_suite "rtc_integration_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined host-build/scene_o2_asan.o tests/rtc_integration_test.cpp -o host-build/rtc_integration_test && env -u LD_PRELOAD ./host-build/rtc_integration_test"
add_suite "imu_sleep_integration_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined host-build/scene_o2_asan.o tests/imu_sleep_integration_test.cpp -o host-build/imu_sleep_integration_test && env -u LD_PRELOAD ./host-build/imu_sleep_integration_test"
add_suite "bubble_cat_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined host-build/scene_o2_asan.o tests/bubble_cat_test.cpp -o host-build/bubble_cat_test && env -u LD_PRELOAD ./host-build/bubble_cat_test"
add_suite "web_flasher_compat_test" "node tests/web_flasher_compat_test.mjs"
add_suite "simulate_smoke" "SDL_VIDEODRIVER=dummy ./simulate.sh --smoke-test"
add_suite "round7_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined host-build/scene_o2_asan.o tests/round7_test.cpp -o host-build/round7_test && env -u LD_PRELOAD ./host-build/round7_test"
add_suite "web_flasher_round7_test" "node tests/web_flasher_round7_test.mjs"
add_suite "round8_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined host-build/scene_o2_asan.o tests/round8_test.cpp -o host-build/round8_test && env -u LD_PRELOAD ./host-build/round8_test"
add_suite "web_flasher_round8_test" "node tests/web_flasher_round8_test.mjs"
add_suite "round9_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined host-build/scene_o2_asan.o tests/round9_test.cpp -o host-build/round9_test && env -u LD_PRELOAD ./host-build/round9_test"
add_suite "web_flasher_round9_test" "node tests/web_flasher_round9_test.mjs"
add_suite "round10_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined host-build/scene_o2_asan.o tests/round10_test.cpp -o host-build/round10_test && env -u LD_PRELOAD ./host-build/round10_test"
add_suite "web_flasher_round10_test" "node tests/web_flasher_round10_test.mjs"
add_suite "round11_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined host-build/scene_o2_asan.o tests/round11_test.cpp -o host-build/round11_test && env -u LD_PRELOAD ./host-build/round11_test"
add_suite "round12_test" "c++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined host-build/scene_o2_asan.o tests/round12_test.cpp -o host-build/round12_test && env -u LD_PRELOAD ./host-build/round12_test"
add_suite "web_flasher_round11_test" "node tests/web_flasher_round11_test.mjs"

# Launch bounded worker pool (order-preserving output + strict exit code check for every suite).
declare -a PIDS=()
declare -a RC=()
running=0

for idx in "${!NAMES[@]}"; do
  name="${NAMES[$idx]}"
  cmd="${CMDS[$idx]}"
  log="host-build/logs/${name}.log"
  rcfile="host-build/logs/${name}.rc"
  rm -f "$log" "$rcfile"
  (
    set +e
    bash -o pipefail -c "$cmd" >"$log" 2>&1
    echo "$?" >"$rcfile"
  ) &
  PIDS[$idx]=$!
  running=$((running + 1))
  if [ "$running" -ge "$MAX_JOBS" ]; then
    wait -n 2>/dev/null || wait "${PIDS[0]}"
    running=$((running - 1))
  fi
done

wait

failed=0
for idx in "${!NAMES[@]}"; do
  name="${NAMES[$idx]}"
  log="host-build/logs/${name}.log"
  rcfile="host-build/logs/${name}.rc"
  code="$(cat "$rcfile" 2>/dev/null || echo 1)"
  if [ -s "$log" ]; then
    cat "$log"
  fi
  if [ "$code" != "0" ]; then
    echo "[FAIL] suite=${name} exit=${code}" >&2
    failed=$((failed + 1))
  fi
done

if [ "$failed" -gt 0 ]; then
  echo "TEST SUITE FAILED (${failed}/${#NAMES[@]} suites failed)" >&2
  exit 1
fi
echo "ALL ${#NAMES[@]} AUTOMATED SUITES PASSED (MAX_JOBS=${MAX_JOBS})"
