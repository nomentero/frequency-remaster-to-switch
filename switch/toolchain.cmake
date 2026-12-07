# The game runs as a static program below 4 GiB that switch/loader starts, without the libnx runtime.
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR aarch64)
set(NINTENDO_SWITCH TRUE)

set(devkitpro /opt/devkitpro)
set(CMAKE_C_COMPILER ${devkitpro}/devkitA64/bin/aarch64-none-elf-gcc)
set(CMAKE_CXX_COMPILER ${devkitpro}/devkitA64/bin/aarch64-none-elf-g++)
set(CMAKE_ASM_COMPILER ${devkitpro}/devkitA64/bin/aarch64-none-elf-gcc)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

set(flags "-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -ftls-model=local-exec -fno-pie -ffunction-sections -fdata-sections")
string(APPEND flags " -D__SWITCH__ -D_GNU_SOURCE -isystem ${devkitpro}/libnx/include")
set(CMAKE_C_FLAGS_INIT "${flags}")
set(CMAKE_CXX_FLAGS_INIT "${flags}")

set(CMAKE_FIND_ROOT_PATH ${devkitpro}/portlibs/switch)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
set(ENV{PKG_CONFIG_LIBDIR} ${devkitpro}/portlibs/switch/lib/pkgconfig)

set(libraries "-Wl,--start-group -lstdc++ -lc -lm -lgcc -lsysbase -Wl,--end-group")
set(CMAKE_C_STANDARD_LIBRARIES_INIT "${libraries}")
set(CMAKE_CXX_STANDARD_LIBRARIES_INIT "${libraries}")
