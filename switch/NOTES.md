# Nintendo Switch port notes

## Results on hardware

| Test             | Source           | Result                                                      |
| ---------------- | ---------------- | ----------------------------------------------------------- |
| Start a program  | `hello/main.c`   | Passed                                                      |
| Memory layout    | `memory/main.c`  | The program loads above 4 GiB. Addresses below are unmapped |
| Write below 4 GiB | `lowmap/main.c` | Passed at `0x10000000`                                      |
| Run below 4 GiB  | `lowexec/main.c` | Passed at `0x10000000`                                      |

## Compile probe

`probe.sh` compiled 683 of 726 sources with devkitA64. The probe does not link, and it omits the
include paths of several libraries.

## Open work

1. Load a statically linked program below 4 GiB, with a loader that applies the segment
   permissions and provides the system services of libnx.
2. Place the heap and the thread stacks of the game below 4 GiB.
3. Resolve the remaining compile failures (POSIX calls, MIPS inline assembly, missing libraries).
4. Replace the platform layer (graphics, audio, controllers, and files).
5. Measure the speed on the console.
