#!/usr/bin/env bash
# Checks formatting with clang-format and runs clang-tidy on the production code, as CI does.
# Usage: ./scripts/lint.sh
set -euo pipefail

cd "$(dirname "$0")/.."

echo "=== clang-format ==="
git ls-files -z '*.cpp' '*.hpp' | xargs -0 clang-format-18 --dry-run --Werror

echo "=== clang-tidy ==="
cmake -S . -B build-lint -DBUILD_TESTING=OFF > /dev/null
mapfile -t sources < <(git ls-files 'src/*.cpp' 'apps/*.cpp')
run-clang-tidy-18 -quiet -p build-lint "${sources[@]}"
