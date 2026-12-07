# The native executable. It links every game archive the Emotion Engine build links, the Sony MPEG
# sample, and host/ in place of the Sony libraries, the runtime, and the start-up code under sce/ee.

# host/core/include comes first, so that a header there can adjust the Sony header it wraps.
target_include_directories(resonance_common BEFORE
                           INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/core/include")

# The game's main() is a routine host/core/main.cpp calls on the game's thread.
target_compile_definitions(resonance_main PRIVATE main=GameMain)

set(RESONANCE_EZMPEG_SAMPLE_DIR "${CMAKE_SOURCE_DIR}/sce/ee/sample")
add_library(
  resonance_ezmpeg STATIC
  "${RESONANCE_EZMPEG_SAMPLE_DIR}/audiodec.c"
  "${RESONANCE_EZMPEG_SAMPLE_DIR}/disp.c"
  "${RESONANCE_EZMPEG_SAMPLE_DIR}/readbuf.c"
  "${RESONANCE_EZMPEG_SAMPLE_DIR}/strfile.c"
  "${RESONANCE_EZMPEG_SAMPLE_DIR}/vibuf.c"
  "${RESONANCE_EZMPEG_SAMPLE_DIR}/videodec.c"
  "${RESONANCE_EZMPEG_SAMPLE_DIR}/vobuf.c")
target_link_libraries(resonance_ezmpeg PRIVATE resonance_common)
# The movie's IOP buffers come from host/mpeg/mpeg.cpp; its sound driver calls go to
# host/audio/audio.cpp's sceSdRemote(), which plays its PCM.
set_source_files_properties(
  "${RESONANCE_EZMPEG_SAMPLE_DIR}/audiodec.c"
  PROPERTIES COMPILE_DEFINITIONS
             "sceSifAllocIopHeap=HostMovieAllocIop;sceSifFreeIopHeap=HostMovieFreeIop")

# The Sony library units that are plain C with no hardware access (the VU0 arithmetic, the packet
# builders, and the MIDI input stream) link unchanged.
add_executable(
  resonance_host
  core/cycles.cpp
  core/extras.cpp
  core/guide.cpp
  core/guidefont.S
  core/heap.c
  core/libc.c
  core/logs.cpp
  core/main.cpp
  core/progress.cpp
  core/results.cpp
  core/settings.c
  core/vumicrocode.S
  gfx-null/gfx.cpp
  gfx-null/libgraph.c
  io/disc.cpp
  io/memcard.cpp
  io/pad.cpp
  io/stdio.cpp
  kernel/iop.cpp
  kernel/kernel.cpp
  mpeg/mpeg.cpp
  net/lobby.cpp
  net/netgame.cpp
  net/online.cpp
  stubs/stubs.S
  stubs/unimplemented.c
  "${CMAKE_SOURCE_DIR}/sce/ee/src/libgifpk.c"
  "${CMAKE_SOURCE_DIR}/sce/ee/src/libvifpk.c"
  "${CMAKE_SOURCE_DIR}/sce/ee/src/libvu0.c"
  "${CMAKE_SOURCE_DIR}/sce/ee/src/msin.c")
# The online page and the EXTRAS screen add their prompts to the script's help strings.
target_include_directories(resonance_host PRIVATE "${CMAKE_SOURCE_DIR}/src/python/PC"
                                                  "${CMAKE_SOURCE_DIR}/3rdparty/Python-2.0/Include")
# dlmalloc is compiled as released.
set_source_files_properties(core/heap.c PROPERTIES COMPILE_OPTIONS -w)
set_source_files_properties(
  core/vumicrocode.S
  PROPERTIES COMPILE_OPTIONS "-Wa,-I${CMAKE_CURRENT_SOURCE_DIR}/core"
             OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/core/vu0microcode.bin;\
${CMAKE_CURRENT_SOURCE_DIR}/core/vu1microcode.bin")
set_source_files_properties(
  core/guidefont.S PROPERTIES COMPILE_OPTIONS "-Wa,-I${CMAKE_CURRENT_SOURCE_DIR}/core"
                              OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/core/guidefont.bin")

# The metagame screens and the script interface link whole, as in the Emotion Engine build.
set(RESONANCE_HOST_ARCHIVES ${RESONANCE_LIBRARIES})
list(REMOVE_ITEM RESONANCE_HOST_ARCHIVES resonance_met resonance_script)
target_link_libraries(
  resonance_host
  PRIVATE resonance_common
          -Wl,--whole-archive
          resonance_met
          resonance_script
          -Wl,--no-whole-archive
          -Wl,--start-group
          ${RESONANCE_HOST_ARCHIVES}
          resonance_ezmpeg
          -Wl,--end-group)
# host/stubs/gen-stubs.py reads the link errors by their symbol names.
target_link_options(resonance_host PRIVATE -Wl,--no-demangle)

# The commit a build is from, for the PS5 updater (ps5/ps5.c) and the crash reports
# (core/logs.cpp); host/ps5/build.sh passes it.
set(FREQ_VERSION "" CACHE STRING "The commit the build is made from")
if(FREQ_VERSION)
  set_source_files_properties(ps5/ps5.c core/logs.cpp PROPERTIES COMPILE_DEFINITIONS
                                                                 FREQ_VERSION="${FREQ_VERSION}")
endif()

# host/mpeg decodes the movies with libavcodec (FFmpeg, LGPL), linked dynamically.
if(NINTENDO_SWITCH)
  get_target_property(HOST_SOURCES resonance_host SOURCES)
  list(REMOVE_ITEM HOST_SOURCES core/heap.c core/logs.cpp net/online.cpp)
  set_property(TARGET resonance_host PROPERTY SOURCES ${HOST_SOURCES} switch/gl.cpp
                                                   switch/libc.cpp switch/logs.cpp
                                                   switch/online.cpp switch/services.cpp
                                                   switch/forward.cpp)

  # The program is the payload of switch/loader. It links as one static image with no libnx, and
  # SDL2 stays in the loader: the game calls it through stubs.
  file(STRINGS "${CMAKE_SOURCE_DIR}/switch/forward.txt" FORWARDED)
  list(LENGTH FORWARDED FORWARDED_COUNT)
  set(FORWARD_ASM "    .bss\n    .balign 8\n    .global forwardTable\nforwardTable:\n")
  string(APPEND FORWARD_ASM "    .skip ${FORWARDED_COUNT} * 8\n    .text\n    .set forwardIndex, 0\n")
  string(APPEND FORWARD_ASM "    .macro FORWARD name\n    .global \\name\n    .type \\name, %function\n")
  string(APPEND FORWARD_ASM "\\name:\n    adrp x16, forwardTable\n")
  string(APPEND FORWARD_ASM "    add x16, x16, :lo12:forwardTable\n")
  string(APPEND FORWARD_ASM "    ldr x16, [x16, #(forwardIndex * 8)]\n    br x16\n")
  string(APPEND FORWARD_ASM "    .set forwardIndex, forwardIndex + 1\n    .endm\n")
  set(FORWARD_NAMES "")
  foreach(name IN LISTS FORWARDED)
    string(APPEND FORWARD_ASM "    FORWARD ${name}\n")
    string(APPEND FORWARD_NAMES "\"${name}\",\n")
  endforeach()
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/forward.S" "${FORWARD_ASM}")
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/forward_names.inc" "${FORWARD_NAMES}")
  target_include_directories(resonance_host PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
  target_sources(
    resonance_host
    PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/forward.S"
            "${CMAKE_SOURCE_DIR}/switch/loader/payload.c"
            "${CMAKE_SOURCE_DIR}/switch/loader/runtime.c"
            "${CMAKE_SOURCE_DIR}/switch/loader/codeheap.c")
  set_source_files_properties("${CMAKE_SOURCE_DIR}/switch/loader/payload.c"
                              PROPERTIES COMPILE_DEFINITIONS FREQUENCY_GAME)
  target_link_options(
    resonance_host PRIVATE -nostdlib -static -no-pie -Wl,--gc-sections -Wl,--build-id=none
    "-Wl,-T,${CMAKE_SOURCE_DIR}/switch/loader/payload.ld")
  target_link_libraries(resonance_host PRIVATE -Wl,--start-group -lstdc++ -lc -lm -lgcc -lsysbase
                                               -Wl,--end-group)
  # The game's gzip inflate() apart from zlib's.
  target_compile_definitions(resonance_os PRIVATE inflate=GzipInflate)
  # Some portlibs list libnx, which the payload does not link. An empty archive satisfies -lnx, and
  # any libnx function that is really called shows up as an undefined symbol.
  add_library(nx STATIC "${CMAKE_SOURCE_DIR}/switch/empty.c")
  set_target_properties(nx PROPERTIES ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/stub")
  add_dependencies(resonance_host nx)
  target_link_directories(resonance_host PRIVATE "${CMAKE_BINARY_DIR}/stub")
endif()

if(PS5)
  # The PS5 title: PacBrew's static FFmpeg and what it needs (host/ps5/link-title.sh finds each
  # -l name in the PacBrew sysroot) and the platform layer.
  target_sources(resonance_host PRIVATE ps5/ps5.c ps5/update-files.c ps5/update-sig.c)
  target_link_libraries(resonance_host PRIVATE avcodec swresample avutil x264 lzma curl psl ssl crypto
                        zstd z)
  # The game's gzip inflate() apart from zlib's, which the RADV archive links whole.
  target_compile_definitions(resonance_os PRIVATE inflate=GzipInflate)
  set_property(
    TARGET resonance_host
    APPEND
    PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/ps5/link-title.sh")
else()
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(LIBAVCODEC REQUIRED IMPORTED_TARGET libavcodec libavutil)
  target_link_libraries(resonance_host PRIVATE PkgConfig::LIBAVCODEC)
  # Online play (host/net): the signalling server over HTTPS, and the datagrams' tags.
  # The Switch portlibs do not include libcrypto.
  if(NOT NINTENDO_SWITCH)
    pkg_check_modules(ONLINE REQUIRED IMPORTED_TARGET libcurl libcrypto)
    target_link_libraries(resonance_host PRIVATE PkgConfig::ONLINE)
  endif()
endif()

# The OpenGL backend in host/gfx draws through libps2gfx (Play!, BSD-2) in an SDL2 window.
if(NINTENDO_SWITCH)
  # The loader links SDL2. The game takes the types and the constants from its headers.
  add_library(SDL2::SDL2 INTERFACE IMPORTED)
  set_target_properties(SDL2::SDL2 PROPERTIES INTERFACE_INCLUDE_DIRECTORIES
                                              "/opt/devkitpro/portlibs/switch/include/SDL2")
  set(SDL2_FOUND TRUE)
else()
  find_package(SDL2 QUIET)
endif()
option(RESONANCE_PS2GFX "Draw with host/gfx (OpenGL and SDL2) instead of the null backend"
       ${SDL2_FOUND})
if(RESONANCE_PS2GFX)
  if(NOT NINTENDO_SWITCH)
    find_package(SDL2 REQUIRED)
  endif()
  add_subdirectory(gfx/ps2gfx)
  target_sources(resonance_host PRIVATE gfx/gfx.cpp)
  target_link_libraries(resonance_host PRIVATE ps2gfx SDL2::SDL2)
  # host/gfx/gfx.cpp anchors its screenshots at the breadcrumbs of HostBreadcrumb(const char *).
  target_link_options(
    resonance_host PRIVATE -Wl,--wrap=_Z14HostBreadcrumbPKc
    "-Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/gfx/local-symbols.map")
  set_property(
    TARGET resonance_host
    APPEND
    PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/gfx/local-symbols.map")
endif()

# Sound: the game's own driver on Play!'s SPU2, out through SDL2 (host/audio). It needs SDL2 and the
# Framework libps2gfx vendors, whichever backend draws.
if(NOT NINTENDO_SWITCH)
  find_package(SDL2 REQUIRED)
endif()
if(NOT TARGET ps2gfx)
  add_subdirectory(gfx/ps2gfx)
endif()
add_subdirectory(audio)
target_link_libraries(resonance_host PRIVATE resonance_audio)
