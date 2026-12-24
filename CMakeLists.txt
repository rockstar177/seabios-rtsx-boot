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
#     -DSEABIOS_SRC=~/Projects/Lenovo_G580_coreboot/coreboot/payloads/external/SeaBIOS/seabios/src
#
# (adjust to wherever your SeaBIOS tree actually lives).
set(SEABIOS_SRC "" CACHE PATH "~/Projects/Lenovo_G580_coreboot/coreboot/payloads/external/SeaBIOS/seabios/src")

add_library(rtsx_index EXCLUDE_FROM_ALL
    src/usb-rtsx.c
)

target_include_directories(rtsx_index PRIVATE src)

if(SEABIOS_SRC)
    # SeaBIOS code includes both top-level ("block.h", "std/disk.h") and
    # hw/ siblings ("usb.h", "blockcmd.h"), so add both roots.
    target_include_directories(rtsx_index PRIVATE
        "${SEABIOS_SRC}"
        "${SEABIOS_SRC}/hw"
    )
else()
    message(STATUS
        "SEABIOS_SRC not set — SeaBIOS headers won't resolve in the IDE. "
        "Pass -DSEABIOS_SRC=/path/to/seabios/src to fix navigation.")
endif()

# Freestanding; never actually linked — code model only.
set_target_properties(rtsx_index PROPERTIES LINKER_LANGUAGE C)
