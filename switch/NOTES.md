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

`probe.sh` now configures the project with `toolchain.cmake` and builds it with `make -k`.
Configuring passes. GLEW now asks the loader for OpenGL functions through `HostApi.getProcAddress`,
which the loader does not implement yet (it needs EGL). The vendored AArch64 back end and the Play!
sources compile. The remaining first errors are in `host/core`, `host/io`, `host/net`, and
`host/gfx-null`, which use `sys/mman.h`, `sys/syscall.h`, `dlfcn.h`, and OpenSSL. They are the Linux
layer that the loader replaces on the Switch: low memory, threads, files, and the network. The build
stops before the link.

## Generated code

Play! compiles VU microcode at run time. The AArch64 back end comes from Play!-CodeGen, commit
a5009f7. `loader/main.c` maps a 16 MiB code region with `jitCreate`, which gives a writable view
and an executable view, and `loader/codeheap.c` allocates blocks in it.

The loader test runs generated instructions and rewrites them. The tester reported that it passed
on hardware. The vendored back end itself has not run on the console yet.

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
`sce/ee/include/eekernel.h` is zero there). The new layout has not run on hardware yet.

## Open work

1. Create the EGL context in the loader and implement `getProcAddress`.
2. Replace the Linux layer of `host/core`, `host/io`, and `host/net` on the Switch.
3. Fix the remaining compile and link failures.
4. Create the game threads without detached thread support, and with the stacks of `host/kernel`.
5. Run it inside `loader/`, with graphics, audio, controller, and file services.
6. Measure the speed on the console.
