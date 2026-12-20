#!/bin/sh
# Builds and runs the host tests (book import and page layout) with g++.
# Usage: test/host/run.sh <book.epub|book.txt> [more books...]
set -e
cd "$(dirname "$0")/../.."
out=build-host
mkdir -p "$out"
CXX="${CXX:-g++}"
FLAGS="-std=gnu++17 -O2 -DHOST_TEST -Itest/host/stub -Isrc"
$CXX $FLAGS test/host/convert_test.cpp src/convert.cpp -lz -o "$out/convert_test"
$CXX $FLAGS test/host/layout_test.cpp src/layout.cpp src/gfx.cpp src/fonts.cpp -o "$out/layout_test"
for b in "$@"; do
  n="$out/$(basename "$b")"
  "$out/convert_test" "$b" "$n.txt" "$n.toc"
  for rot in 1 0; do
    for size in 0 1 2 3; do
      "$out/layout_test" "$n.txt" $size "$out" $rot
    done
  done
done
