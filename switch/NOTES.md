# Nintendo Switch port notes

## Results on hardware

| Test             | Source           | Result                                                      |
| ---------------- | ---------------- | ----------------------------------------------------------- |
| Start a program  | `hello/main.c`   | Passed                                                      |
| Memory layout    | `memory/main.c`  | The program loads above 4 GiB. Addresses below are unmapped |
| Write below 4 GiB | `lowmap/main.c` | Passed at `0x10000000`                                      |
| Run below 4 GiB  | `lowexec/main.c` | Passed at `0x10000000`                                      |

`loader/` passed on hardware. It loads a freestanding program at `0x10000000` with separate code,
constant, and data permissions, runs it on a stack below 4 GiB, and lends it a print function. The
program does not have a C library, a heap, threads, or thread local storage.

The loader then gave the program a heap after its image and read functions for
`sdmc:/switch/frequency/disc.iso` or `disc.bin`. The tester reported that the whole test passed
(heap check and `SCUS_971.25` found). The heap size shown on screen is not recorded.

The tester also reported that the C and C++ libraries and the thread test (`std::thread`, mutexes,
condition variables, and thread local storage) passed. `loader/runtime.c` forwards the libsysbase
hooks to `loader/threads.c`. Detached threads are not supported yet.

## Compile probe

`probe.sh` compiled 683 of 726 sources with devkitA64. The probe does not link, and it omits the
include paths of several libraries.

## Open work

1. Give the loaded program a C library and C++ runtime, with the system services of libnx provided
   by the loader.
2. Place the heap and the thread stacks of the game below 4 GiB.
3. Resolve the remaining compile failures (POSIX calls, MIPS inline assembly, missing libraries).
4. Replace the platform layer (graphics, audio, controllers, and files).
5. Measure the speed on the console.
