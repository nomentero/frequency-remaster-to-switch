#!/usr/bin/env bash
# Compiles each game source on its own for the Switch and reports the failures. Nothing is linked.
set -uo pipefail

export PATH="/opt/devkitpro/devkitA64/bin:$PATH"
libnx=/opt/devkitpro/libnx
out=out/probe
mkdir -p "$out"

common=(-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE -O1 -c -w
    -fno-delete-null-pointer-checks -fwrapv
    -D__SWITCH__ -D_EE -DRESONANCE_HOST -DENABLE_PATCHES
    -Ihost/core/include -Isrc -Isce/ee/include -Isrc/python/PC -I3rdparty/Python-2.0/Include
    -I"$libnx/include")

total=0
failed=0
: > "$out/errors.log"
while IFS= read -r source; do
    total=$((total + 1))
    case "$source" in
    *.cpp) compile=(aarch64-none-elf-g++ -std=c++23 -fno-sized-deallocation) ;;
    *) compile=(aarch64-none-elf-gcc -std=gnu99) ;;
    esac
    if ! "${compile[@]}" "${common[@]}" "$source" -o "$out/object.o" 2> "$out/one.log"; then
        failed=$((failed + 1))
        echo "== $source" >> "$out/errors.log"
        grep -m 5 -E 'error' "$out/one.log" >> "$out/errors.log"
    fi
done < <(find src sce/ee/src host -name '*.c' -o -name '*.cpp' | grep -vE '/(ps5|vendor)/' | sort)

echo "PROBE: $((total - failed)) of $total files compile, $failed fail"
echo 'PROBE: most frequent errors'
grep -E 'error' "$out/errors.log" | sed -E 's/^.*(fatal error|error): //' | sort | uniq -c |
    sort -rn | head -40
echo 'PROBE: details'
head -c 60000 "$out/errors.log"
