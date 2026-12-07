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

## CMake build

`probe.sh` configures the project with `toolchain.cmake` and builds it with `make -k`. Every source
compiles now. The link of the host executable lacks 28 symbols. All of them are expected, because
they belong to the payload build and not to this probe:

- `codeAllocate`, `codeCommit`, `codeRelease`, `codeWritable`, `SwitchHostApi`, and
  `SwitchGetProcAddress` come from `switch/loader`.
- `__argdata__`, `_DYNAMIC`, `__got_*`, `__tdata_*`, `__tls_*`, and `__relro_start` come from the
  libnx start files, which `payload.ld` replaces.
- `nir_*` and `spirv_to_nir` come from Mesa archives on the library path, which the payload does
  not link.

The Switch replaces these parts of the Linux layer, in `host/switch/`: `services.cpp` (fixed
memory for the registers and the scratchpad, random bytes, no second heap), `libc.cpp`
(`posix_memalign`, `pread`, `pwrite`, `getpwuid`, `nftw`), `gl.cpp` (OpenGL 1.1 functions through
the loader), `logs.cpp` (no crash report or upload), and `online.cpp` (no online play, no board).
`io/stdio.cpp` opens scripts as memory streams, so `fileno()` fails on them. Python's import may
need it.

## Address map of the game

The game keeps 28 bits of an address for DMA (`ToDmaAddress()` in `src/gfx/gfxdevice.cpp`) and
reaches main memory again at `+0x20000000`. Its static data, heap, and stacks must lie below
`0x10000000`, each range with a second view at `+0x20000000`, and the scratchpad is at `0x70000000`
(`host/core/lowmem.h`). The loader maps its payload at `0x10000000` today, which is too high for the
data. The plan is code and constants at `0x10000000`, and the data, bss, heap, and stacks in one
shared memory object mapped at `0x08000000` and again at `0x28000000`. `alias/main.c` tests that on
the console.

The tester reported, as a game (not an album) launch, that shared memory mapped at `0x08000000` and
`0x28000000` shows writes through both views for sizes up to 2 MiB, and that a 16 KiB object at
`0x70000000` works. Creating 4 MiB or more fails with `0x10801` (kernel `LimitReached`). Shared
memory therefore cannot hold the heap.

The tester also reported that code memory mapped at `0x08000000` takes 1, 64, and 120 MiB, and 8 MiB
at `0x0F800000`, each written and read back and then released. The data, heap, and stacks can
therefore use code memory in `0x08000000` to `0x10000000`. The uncached alias at `+0x20000000` has no
room for them. It has to go from the game's source, or shrink to the few buffers of at most 2 MiB
that shared memory can mirror.

The loader now follows that map. `payload.ld` puts only the code at `0x10000000`. The constants,
data, heap, and stacks fill `0x08000000` to `0x10000000`, one 128 MiB block of code memory. The
game's source no longer adds the `0x20000000` alias on the Switch (`UNCACHED_SEG_BASE` in
`sce/ee/include/eekernel.h` is zero there). The tester reported that the new layout passed on hardware: 127 MB of low memory, the C and C++ libraries, threads, generated code, and the disc read all passed.

## Open work

1. Create the EGL context in the loader and implement `getProcAddress`.
2. Link the host objects into the payload, with `runtime.c` and `payload.ld`, and call the game's
   `main` from `payloadMain`.
3. Register a file device in the payload that forwards `open`, `read`, `write`, `close`, `lseek`,
   `stat`, `mkdir`, `unlink`, `rename`, and directory calls to the loader, which has the SD card.
4. Create the game threads without detached thread support, and with the stacks of `host/kernel`.
5. Provide audio, controller, and window services from the loader.
6. Measure the speed on the console.
