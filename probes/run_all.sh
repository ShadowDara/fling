#!/usr/bin/env bash
# Usage: ./run_all.sh /pfad/zum/fling-projekt
# Baut Fling mit ASan/UBSan, baut den Treiber und fuehrt alle Skripte aus.
set -u
SRC="${1:?Pfad zum Fling-Projekt (mit CMakeLists.txt und cpp/)}"
HERE="$(cd "$(dirname "$0")" && pwd)"
B="$HERE/build"; mkdir -p "$B"
cmake -S "$SRC" -B "$B" -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-g -fsanitize=address,undefined" >/dev/null && cmake --build "$B" -j >/dev/null || exit 1
g++ -std=c++20 -g -fsanitize=address,undefined -I "$SRC/cpp" "$HERE/drv.cpp" "$B/libfling.a" -o "$HERE/drv" || exit 1
python3 "$HERE/gen_perf.py" 2>/dev/null || (cd "$HERE" && python3 gen_perf.py)
for f in "$HERE"/scripts/*.fl; do
  echo "=== $(basename "$f"): $(head -c 70 "$f" | tr '\n' '~')"
  timeout 30 "$HERE/drv" "$f" 2>&1 | grep -v -E '^\s+#[0-9]+ |^$|Direct leak|Indirect leak|LeakSan' | head -6
  echo "rc=${PIPESTATUS[0]}"
done
