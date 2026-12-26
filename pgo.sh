#!/usr/bin/env bash
# Build the benchmark, record a profile from a training run, rebuild using it.
set -euo pipefail
cd "$(dirname "$0")"
rm -rf build-pgo

prefix=()
if command -v brew >/dev/null; then prefix=("-DCMAKE_PREFIX_PATH=$(brew --prefix)"); fi

cmake -S . -B build-pgo ${prefix[@]+"${prefix[@]}"} -DLOB_PGO=generate
cmake --build build-pgo --target lob_benchmark
./build-pgo/lob_benchmark 7   # train on a different seed from the one measured

# Clang needs the raw profiles merged; GCC does not.
if compgen -G "build-pgo/profile/*.profraw" >/dev/null; then
    if command -v xcrun >/dev/null; then merge=(xcrun llvm-profdata); else merge=(llvm-profdata); fi
    "${merge[@]}" merge -o build-pgo/profile/merged.profdata build-pgo/profile/*.profraw
fi

cmake -S . -B build-pgo -DLOB_PGO=use
cmake --build build-pgo --target lob_benchmark --clean-first
