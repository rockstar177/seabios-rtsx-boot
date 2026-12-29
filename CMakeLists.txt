cmake_minimum_required(VERSION 3.16)
project(seabios_rtsx_boot C)

# NOTE: this is NOT a real build.
#
# usb-rtsx.c compiles only inside the SeaBIOS tree (freestanding, SeaBIOS
# headers + Kconfig, built by coreboot). This file exists purely so an IDE
# (Qt Creator, VS Code, CLion, ...) can index the sources, resolve includes
# and give navigation / autocompletion. The target is EXCLUDE_FROM_ALL and is
# never meant to link.
set(CMAKE_C_STANDARD 11)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)   # Qt Creator / clangd pick this up

# Point this at the SeaBIOS src/ that coreboot builds, so <usb.h>, <block.h>,
# <blockcmd.h>, ... resolve in the editor. Example:
#
#   cmake -B build \
#     -DSEABIOS_SRC=
#
# (adjust to wherever your SeaBIOS tree actually lives).

set(SEABIOS_SRC "" CACHE PATH
    "Path to the SeaBIOS src/ dir coreboot builds (pass -DSEABIOS_SRC=...)")
add_library(rtsx_index EXCLUDE_FROM_ALL
    src/usb-rtsx.c
    src/usb-rtsx.h
)
target_include_directories(rtsx_index PRIVATE src)

if(SEABIOS_SRC)
    # SeaBIOS code includes both top-level ("block.h", "std/disk.h") and
    # hw/ siblings ("usb.h", "blockcmd.h"), so add both roots.
    target_include_directories(rtsx_index PRIVATE
        "${SEABIOS_SRC}"
        "${SEABIOS_SRC}/hw"
        "${SEABIOS_SRC}/../out"
    )
else()
    message(STATUS
        "SEABIOS_SRC not set — SeaBIOS headers won't resolve in the IDE. "
        "Pass -DSEABIOS_SRC=/path/to/seabios/src to fix navigation.")
endif()
add_compile_definitions(CONFIG_RTSX=1)
# Freestanding; never actually linked — code model only.
set_target_properties(rtsx_index PROPERTIES LINKER_LANGUAGE C)


# реальная сборка SeaBIOS (Makefile лежит на уровень выше src/)
add_custom_target(seabios
    COMMAND make -C "${SEABIOS_SRC}/.." -j
    USES_TERMINAL
    COMMENT "Building SeaBIOS")

# запуск в QEMU
add_custom_target(run_qemu
    COMMAND qemu-system-x86_64 -bios "${SEABIOS_SRC}/../out/bios.bin" -serial stdio
    USES_TERMINAL
    DEPENDS seabios
    COMMENT "Running SeaBIOS in QEMU")
