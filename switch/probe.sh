#!/usr/bin/env bash
# Builds the game with the Switch toolchain as far as it goes, and summarizes what fails.
set -uo pipefail

mkdir -p out
cmake -S . -B out/game -DCMAKE_TOOLCHAIN_FILE="$PWD/switch/toolchain.cmake" -DRESONANCE_HOST=ON \
    -DRESONANCE_PS2GFX=ON -DCMAKE_BUILD_TYPE=Release > out/configure.log 2>&1
status=$?
echo "PROBE: configure exit $status"
if [ "$status" -ne 0 ]; then
    tail -30 out/configure.log
    exit 0
fi
cmake --build out/game --parallel 4 -- -k > out/build.log 2>&1
echo "PROBE: build exit $?"
echo "PROBE: $(grep -cE '(fatal )?error:' out/build.log) error lines"
echo 'PROBE: most frequent errors'
grep -E '(fatal )?error:' out/build.log | sed -E 's/^.*(fatal error|error): //' | sort | uniq -c |
    sort -rn | head -40
echo 'PROBE: error lines'
grep -E '(fatal )?error:' out/build.log | sed "s#$PWD/##" | cut -c1-200 | sort -u | head -60
echo 'PROBE: failing files'
grep -E '(fatal )?error:' out/build.log | cut -d: -f1 | sed "s#^$PWD/##" | sort | uniq -c | head -60
echo 'PROBE: link'
grep -oE "undefined reference to \`[^']+'" out/build.log | sort -u | wc -l
echo 'PROBE: undefined symbols'
grep -oE "undefined reference to \`[^']+'" out/build.log | sed -E "s/undefined reference to \`//; s/'$//" | sort -u > out/undefined.txt
wc -l < out/undefined.txt
head -150 out/undefined.txt
