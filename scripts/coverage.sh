#!/usr/bin/env bash
# Builds with gcov instrumentation, runs every test, and writes a coverage report of src/ and include/.
# Needs gcovr (sudo apt install gcovr) and vcan0 for the SocketCAN tests (scripts/setup_vcan.sh).
# Usage: ./scripts/coverage.sh   then open build-coverage/report/index.html
set -euo pipefail

cd "$(dirname "$0")/.."

readonly dir=build-coverage
if [[ ! -f "${dir}/CMakeCache.txt" ]]; then
    cmake -S . -B "$dir" -DCMAKE_BUILD_TYPE=Debug -DCVC_WERROR=ON -DCVC_COVERAGE=ON
fi
cmake --build "$dir" -j

# Counts from an earlier run would add up with this one.
find "$dir" -name '*.gcda' -delete
ctest --test-dir "$dir" --output-on-failure

mkdir -p "${dir}/report"
gcovr --root . --filter 'src/' --filter 'include/' --html-details "${dir}/report/index.html" --print-summary "$dir" \
    | tee "${dir}/report/summary.txt"
