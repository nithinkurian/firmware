#!/usr/bin/env bash
set -euo pipefail

echo "Running local checks for build.sh and run.sh"

ROOT="$(dirname "$0")/.."

for script in "$ROOT/build.sh" "$ROOT/run.sh"; do
    echo "== $script"
    echo "1) Shell syntax check"
    bash -n "$script"
    echo "  OK"

    if command -v shellcheck >/dev/null 2>&1; then
        echo "2) shellcheck lint"
        shellcheck "$script" || (echo "shellcheck failed"; exit 2)
        echo "  OK"
    else
        echo "2) shellcheck not installed; skipping shellcheck step"
    fi
done

echo "All checks passed"
