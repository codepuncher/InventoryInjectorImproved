#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/.."

find src test \( -name '*.cpp' -o -name '*.h' \) -print0 | xargs -0 scripts/clang-format.sh -i
