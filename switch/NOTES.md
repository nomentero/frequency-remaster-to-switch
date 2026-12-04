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

## Compile and link probe

`probe.sh` compiles 679 of 715 sources with devkitA64, then links them. The link lacks 223 symbols.
The probe leaves out the include paths of several libraries. By symbol name, the groups are these:

- The embedded Python 2.0 interpreter, from `3rdparty/Python-2.0`.
- The movie player, from `sce/ee/sample`.
- Graphics, audio, and other `Host*` services of `host/`.
- Sony library routines (`sce*`), which the Linux build resolves with `host/stubs`.
- The 36 sources that fail to compile.

## Open work

1. Add the missing sources and include paths to the probe, and fix the compile failures.
2. Create the game threads without detached thread support, and with the stacks of `host/kernel`.
3. Replace the platform layer (graphics, audio, controllers, and files).
4. Measure the speed on the console.
