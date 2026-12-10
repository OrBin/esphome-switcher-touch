#!/usr/bin/env bash
# Run a script in this folder with capstone 6 (needed for Xtensa): d.sh <script.py> [args]
exec uv run -q --prerelease=allow --with "capstone>=6.0.0a1" python -I "$(dirname "$0")/$1" "${@:2}"
