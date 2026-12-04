#!/usr/bin/env bash
# Lists the symbols the C and C++ libraries require from a program without the libnx startup code.
set -uo pipefail

export PATH="/opt/devkitpro/devkitA64/bin:$PATH"
mkdir -p out

aarch64-none-elf-g++ -march=armv8-a -mtp=soft -O2 -fno-pie -ffunction-sections -c -std=c++23 \
    -Iswitch/loader switch/runtime/test.cpp -o out/test.o
aarch64-none-elf-g++ -march=armv8-a -mtp=soft -no-pie -static -nostdlib -Wl,--gc-sections \
    -Wl,-e,payloadTest out/test.o -Wl,--start-group -lstdc++ -lc -lm -lgcc -lsysbase \
    -Wl,--end-group -o out/test.elf 2> out/link.log
echo "LINK: exit $?"
grep -oE "undefined reference to \`[^']+'" out/link.log | sort | uniq -c
grep -v 'undefined reference' out/link.log | head -20
if [ -f out/test.elf ]; then
    aarch64-none-elf-nm -C out/test.elf | grep -E ' [TtWw] _?_?(sbrk|write|read|getreent|aarch64|syscall|malloc_lock)'
    aarch64-none-elf-readelf -S -W out/test.elf
fi
echo 'LINK: weak and thread symbols'
aarch64-none-elf-nm out/test.elf | grep -E ' [wv] |__syscall|read_tp|tdata|tbss|fake_heap'
aarch64-none-elf-readelf -l -W out/test.elf | grep -E 'TLS|LOAD'
for symbol in __getreent _sbrk_r __malloc_lock; do
    echo "LINK: $symbol"
    aarch64-none-elf-objdump -d --no-show-raw-insn --disassemble="$symbol" out/test.elf | tail -n +7
done
