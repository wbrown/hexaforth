#
# The kernels, for QEMU's virt machine.  A kernel is for one size of cell:
#
#   64 bits   baremetal/hexaforth.S, the small one, and
#             baremetal/hexaforth-fast.S, decoded by table, which behave the
#             same.  They are AArch64, whose register is a cell
#   16 bits   baremetal/hexaforth-thumb.S, which is Thumb-2 and runs on a
#             Cortex-A7
#
# A kernel is built for the machine of util/machines that has its cell: that
# machine's sizes are what the assembler is told, and the nucleus of a
# system with those sizes is the image a kernel has in it.  Everything made
# is in build/kernel/.
#
#   check       runs each kernel against vm.c, and the desktop on QEMU with
#               each, with the others
#   run         boots KERNEL in QEMU, at its serial console.  `bye` ends it
#   demo        boots it into the desktop, with a disk, a keyboard and a
#               pointer.  It wants a QEMU with a display; the serial
#               console types into the front window too, and ^Q leaves the
#               desktop for the serial prompt, where `bye` ends it
#   demo-boot   the same, started with only the kernel's ROM in memory
#   run-16, demo-16, demo-boot-16
#               the same three of the 16-bit kernel, run-16 from its ROM.
#               The two demos take STRICT, SCALE, MIPS and DISK
#   demo-test   drives that desktop with no display and checks its screen,
#               as check does, on the kernel that is said here
#   demo-time   says when the desktop is ready and when its picture is made,
#               with the Mandrill on its disk, its grays, and its grays at
#               half its size
#   size        how big the kernel is
#
# and what those without a 16 in their names are of is said when CMake is
# run, and kept until it is said otherwise
# (cmake -DMIPS=5 -DKERNEL=hexaforth-fast build/cmake):
#
#   KERNEL      which kernel: hexaforth, or hexaforth-fast
#   STRICT      the kernel halts on a fetch or a store outside memory
#   SCALE       each pixel that many across and down, for a screen whose
#               own pixels are small; demo-test then checks as well that
#               every pixel came out as a whole block
#   MIPS        that many million instructions a second and no more,
#               however fast the host is, evenly, so the machine is as slow
#               as one of that speed and as smooth.  It may have a fraction
#   DISK        the disk gives and takes that many thousand bytes a second
#               and no more, as a floppy did: about 40 for an 8-inch one at
#               double density, 23 for a 5 1/4-inch one, half of each at
#               single density.  It is QEMU that holds the drive to it, and
#               it is the rate and no more: no head moves and nothing has
#               to come round.  demo and demo-time take it
#
# Unless they are said, the machine is the one the project is there to
# show: the small kernel, each pixel drawn twice across and down, a million
# instructions a second, and an 8-inch floppy.  MIPS and DISK said as
# nothing hold the machine to no speed (cmake -DMIPS= -DDISK= -DSCALE=1
# build/cmake is the machine as fast as the host makes it).  A value said
# once is kept: cmake -USCALE -UMIPS -UDISK build/cmake has these defaults
# again.  The tests the target `check` runs are not of these: they say
# their own.
#
set(KERNELS_OF 64)
set(KERNEL hexaforth CACHE STRING "which kernel run, demo, demo-test, demo-time and size are of: hexaforth or hexaforth-fast")
option(STRICT "that kernel halts on a fetch or a store outside memory" OFF)
set(SCALE 2 CACHE STRING "how many across and down the bridge draws each pixel of the display")
set(MIPS 1 CACHE STRING "the million instructions a second that kernel is held to; none, if it is said as nothing")
set(DISK 40 CACHE STRING "the thousand bytes a second the disk is held to; none, if it is said as nothing")

if(KERNELS_OF IN_LIST MACHINES)

set(KB ${BUILD}/kernel)
set(OF_KERNEL ${BUILD}/virt)
set(LOAD 0x40080000)                # where a kernel is linked to start, in the memory of QEMU's virt machine

# The bits of each kernel's cell, and what follows from them: the system
# whose image the kernel has in it, and the instruction set it is assembled
# for.  The 16-bit kernel uses only what a Cortex-M3 has, and the assembler
# refuses anything else.
set(CELL_OF_hexaforth 64)
set(CELL_OF_hexaforth-fast 64)
set(CELL_OF_hexaforth-thumb 16)
set(SYSTEM_OF_64 virt)
set(SYSTEM_OF_16 virt-16)
set(SET_OF_64 aarch64-none-elf)
set(SET_OF_16 thumbv7m-none-eabi)

# The linker loads a kernel's ELF headers too, at an address it picks for the
# instruction set.  For Thumb that address is where QEMU puts its device
# tree, so the 16-bit kernel's headers are placed in the 64KB below it.
set(LINKED_64)
set(LINKED_16 --image-base=0x40070000)

# QEMU, as the machine the kernels of a cell are for.
set(QEMU_64 ${QEMU_AARCH64} -M virt -cpu cortex-a53 -nic none)
set(QEMU_16 ${QEMU_ARM} -M virt -cpu cortex-a7 -nic none)

# The machine a kernel is: QEMU's virt, which has the sizes of a machine of
# util/machines and a disk of its own, a virtio block device.  A machine's
# ROM has the driver of the disk it starts from, so a kernel's system is not
# that machine's: it is made with ROM=virt-disk.fs, in build/virt/ and
# build/virt-16/, as every system is (system).  machine-virt makes its image
# and the disk the desktop is given with it, whose names are that image's,
# and boot-system-virt the image it boots from a disk with and that disk.
# It is made after the machine whose sizes it has, since both write what
# fuse.h keeps in build/.
#
# What its image is made of is the target examine-virt, or examine-virt-16.
# Its ROM has the virtio disk's driver in it, so this is where how long that
# kernel is, and what its ROM has left, is asked.
#
# kernel-parts-CELL makes what the kernels of a cell have in them: the image
# as bytes, or its ROM alone, which is the first 4KB of the image the
# machine boots from a disk with.  What is after a kernel is the machine's
# memory, so a kernel that has only the ROM in it starts with nothing else
# there (doc/boot.md).  And the cases it is run against vm.c on, each with
# what vm.c left of it (difftest_dump).
tool(hex2bin util/hex2bin.c util/image.c)
foreach(CELL 64 16)
    if(NOT CELL IN_LIST MACHINES)
        continue()
    endif()
    set(SYSTEM ${SYSTEM_OF_${CELL}})
    set(AT ${BUILD}/${SYSTEM})
    system(${SYSTEM} ${CELL}
           SET ROM=virt-disk.fs
           AFTER machine-${CELL} ${BUILD}/${CELL}/nuc.hex)
    machine_made(${SYSTEM})
    examined(examine-${SYSTEM} ${AT})
    shortened(shorter-${SYSTEM} ${AT})

    set(SIZES ${SIZES_OF_${CELL}})
    list(TRANSFORM SIZES PREPEND -D)
    set(CROSS_CLANG_${CELL} ${CLANG} --target=${SET_OF_${CELL}} -c ${SIZES})
    add_custom_command(
            OUTPUT            ${KB}/image-${CELL}.bin ${KB}/rom-${CELL}.bin
            COMMAND           ${MKDIR} ${KB}
            COMMAND           hex2bin ${AT}/nuc.hex ${KB}/image-${CELL}.bin
            COMMAND           hex2bin --rom ${AT}/boot/nuc.hex ${KB}/rom-${CELL}.bin
            DEPENDS           hex2bin machine-${SYSTEM} boot-system-${SYSTEM} ${AT}/nuc.hex ${AT}/boot/nuc.hex)
    add_custom_command(
            OUTPUT            ${KB}/cases-${CELL}.bin
            COMMAND           ${MKDIR} ${KB}
            COMMAND           difftest_dump ${KB}/cases-${CELL}.bin ${CELL}
            DEPENDS           difftest_dump)
    add_custom_target(kernel-parts-${CELL} DEPENDS ${KB}/image-${CELL}.bin ${KB}/rom-${CELL}.bin)
    add_custom_target(kernel-cases-${CELL} DEPENDS ${KB}/cases-${CELL}.bin)
endforeach()

# A number that may have a fraction, times a whole number, as a whole
# number: CMake's own arithmetic is of whole numbers.
function(times RESULT NUMBER BY)
    if(NOT "${NUMBER}" MATCHES "^([0-9]*)\\.?([0-9]*)$")
        message(FATAL_ERROR "${NUMBER} is not a number")
    endif()
    set(UNITS "${CMAKE_MATCH_1}")
    set(PARTS "${CMAKE_MATCH_2}")
    string(LENGTH "${PARTS}" DIGITS)
    set(OF 1)
    while(DIGITS GREATER 0)
        math(EXPR OF "${OF} * 10")
        math(EXPR DIGITS "${DIGITS} - 1")
    endwhile()
    foreach(WHICH UNITS PARTS)                          # a number that starts with a nothing is not read as tens
        string(REGEX REPLACE "^0+" "" ${WHICH} "${${WHICH}}")
        if("${${WHICH}}" STREQUAL "")
            set(${WHICH} 0)
        endif()
    endforeach()
    math(EXPR IS "${UNITS} * ${BY} + ${PARTS} * ${BY} / ${OF}")
    set(${RESULT} ${IS} PARENT_SCOPE)
endfunction()

# The bridge that shows the display on QEMU, which a kernel with a display is
# linked after, since the machine's memory runs on from the end of the
# kernel.  Each instruction set has its own (BRIDGE_OF_CELL): bridge(CELL
# SCALED) is the one for the kernels of that cell.  A bridge that draws each
# pixel more than once across and down is another bridge, named for how many.
set(BRIDGE_OF_64 ramfb)
set(BRIDGE_OF_16 ramfb-thumb)
function(bridge CELL SCALED)
    set(WHICH ${BRIDGE_OF_${CELL}})
    set(BRIDGE ${KB}/${WHICH}.o)
    set(TOLD)
    if(NOT SCALED EQUAL 1)
        set(BRIDGE ${KB}/${WHICH}-x${SCALED}.o)
        set(TOLD -DSCALE=${SCALED})
    endif()
    set(BRIDGE ${BRIDGE} PARENT_SCOPE)
    get_property(BRIDGES GLOBAL PROPERTY BRIDGES)
    if(BRIDGE IN_LIST BRIDGES)
        return()
    endif()
    set_property(GLOBAL APPEND PROPERTY BRIDGES ${BRIDGE})
    add_custom_command(
            OUTPUT            ${BRIDGE}
            COMMAND           ${MKDIR} ${KB}
            COMMAND           ${CROSS_CLANG_${CELL}} ${TOLD} ${CMAKE_SOURCE_DIR}/baremetal/${WHICH}.S -o ${BRIDGE}
            DEPENDS           baremetal/${WHICH}.S)
endfunction()
foreach(CELL 64 16)
    if(CELL IN_LIST MACHINES)
        bridge(${CELL} 1)
        bridge(${CELL} ${SCALE})
    endif()
endforeach()
get_property(BRIDGES GLOBAL PROPERTY BRIDGES)
add_custom_target(kernel-bridges DEPENDS ${BRIDGES})

# A kernel: which of them, and how it is built.
#
#   DISPLAY     with the bridge, which it calls
#   PROFILE     the same, counting how often each instruction is executed.
#               The counts are kept 4MB past the stacks, which is clear of
#               the pixels only when they are not scaled, so this is always
#               the plain bridge.  (Nothing reads them now: the target
#               `profile` counts on the reference VM.)
#   STRICT      halting on a fetch or a store outside memory
#   MIPS n      held to that many million instructions a second
#   SCALE n     with the bridge that draws each pixel that many times
#   ROM         with only the kernel's ROM in it and not the image: the
#               machine reads the rest from its disk
#
# Each is another file, named for what it is; KERNEL_FILE is its name, and
# the target kernel-NAME makes what has it: NAME.elf, NAME.bin, which is
# what QEMU's machine has in memory, and NAME.symbols, where its symbols
# are.
function(kernel WHICH)
    cmake_parse_arguments(IS "DISPLAY;PROFILE;STRICT;ROM" "MIPS;SCALE" "" ${ARGN})
    set(NAME ${WHICH})
    set(TOLD)
    set(BRIDGE)
    set(CELL ${CELL_OF_${WHICH}})
    set(PARTS kernel-parts-${CELL})
    if(IS_DISPLAY OR IS_PROFILE)
        list(APPEND PARTS kernel-bridges)
    endif()
    set(IMAGE ${KB}/image-${CELL}.bin)
    if(IS_ROM)
        string(APPEND NAME -rom)
        set(IMAGE ${KB}/rom-${CELL}.bin)
    endif()
    if(IS_PROFILE)
        string(APPEND NAME -profile)
        list(APPEND TOLD -DBRIDGE -DPROFILE)
        bridge(${CELL} 1)
    elseif(IS_DISPLAY)
        string(APPEND NAME -display)
        list(APPEND TOLD -DBRIDGE)
        if(NOT IS_SCALE)
            set(IS_SCALE 1)
        endif()
        bridge(${CELL} ${IS_SCALE})
    endif()
    if(IS_STRICT)
        string(APPEND NAME -strict)
        list(APPEND TOLD -DSTRICT)
    endif()
    if(IS_MIPS)
        string(APPEND NAME -m${IS_MIPS})
        times(IPS ${IS_MIPS} 1000000)
        list(APPEND TOLD -DIPS=${IPS})
    endif()
    if(IS_DISPLAY AND NOT IS_SCALE EQUAL 1)
        string(APPEND NAME -x${IS_SCALE})
    endif()
    set(KERNEL_FILE ${KB}/${NAME} PARENT_SCOPE)
    if(TARGET kernel-${NAME})
        return()
    endif()
    set(FILE ${KB}/${NAME})
    add_custom_command(
            OUTPUT            ${FILE}.o
            COMMAND           ${CROSS_CLANG_${CELL}} "-DIMAGE=\"${IMAGE}\"" ${TOLD}
                                ${CMAKE_SOURCE_DIR}/baremetal/${WHICH}.S -o ${FILE}.o
            DEPENDS           baremetal/${WHICH}.S ${PARTS} ${IMAGE}
            VERBATIM)
    add_custom_command(
            OUTPUT            ${FILE}.elf ${FILE}.bin ${FILE}.symbols
            COMMAND           ${LLD} ${LINKED_${CELL}} -Ttext=${LOAD} -e _start -o ${FILE}.elf ${BRIDGE} ${FILE}.o
            COMMAND           ${OBJCOPY} -O binary ${FILE}.elf ${FILE}.bin
            COMMAND           ${NM} ${FILE}.elf > ${FILE}.symbols
            DEPENDS           ${FILE}.o ${PARTS} ${BRIDGE})
    add_custom_target(kernel-${NAME} DEPENDS ${FILE}.elf ${FILE}.bin ${FILE}.symbols)
    owned(kernel-${NAME} ${FILE}.elf ${FILE}.bin ${FILE}.symbols)
endfunction()

# A kernel against vm.c, which is the machine: the cases difftest_dump
# writes, each with what vm.c left of it, are run on the kernel under
# Unicorn (baremetal/difftest.c).  It is one program for every kernel: it is
# given the image of the kernel's system, which says the machine.
tool(difftest baremetal/difftest.c util/image.c)
find_library(UNICORN unicorn PATHS ${BREW_PREFIX}/lib)
if(UNICORN_HEADER AND UNICORN)      # without it difftest does not build, and says what it has not
    target_include_directories(difftest PRIVATE ${UNICORN_HEADER})
    target_link_libraries(difftest ${UNICORN})
else()
    left_out(difftest)
endif()

# What drives the desktop on QEMU and looks at its screen (baremetal/qemu.c:
# the checks are the reference VM's too, test/deskcheck.c), what only
# watches it, and what says how big a kernel is.  The first two are given
# the QEMU of the kernel's cell (QEMU_CELL).
set(QEMU_SOURCES baremetal/qemu.c test/deskcheck.c test/tables.c test/dither.c bench/tiff.c)
machine_tool(guitest baremetal/guitest.c ${QEMU_SOURCES})
machine_tool(desktime baremetal/desktime.c ${QEMU_SOURCES})
tool(kernel_size baremetal/size.c)

# The tests: each kernel against vm.c; the desktop on QEMU with the small
# one, which halts if it leaves memory; and the desktop with each started
# from its ROM alone.  The fast kernel's desktop is checked only so: it is
# the same checks after a boot and a compile as well, and the kernels'
# devices are the same code.  A desktop's screens, and its copy of the
# disk, are kept in a directory named for the kernel.
#
# A kernel has the machine's image in it, so a test of one needs the kernel
# built, which is built again when the image is; kernel-screens is the
# directories the screens are kept in.  The desktop on QEMU is given the
# machine's disk as well, which has the names that go with that image: a
# kernel and a disk of two builds do not know each other's names.
function(kernel_test WHICH)
    kernel(${WHICH})
    set(CELL ${CELL_OF_${WHICH}})
    set(SYSTEM ${SYSTEM_OF_${CELL}})
    add_test(NAME kernel-${WHICH}
             COMMAND difftest ${KERNEL_FILE}.bin ${KB}/cases-${CELL}.bin ${KERNEL_FILE}.symbols
                              ${BUILD}/${SYSTEM}/nuc.hex)
    needs(kernel-${WHICH} kernel-${WHICH} difftest kernel-cases-${CELL} machine-${SYSTEM})
endfunction()
function(qemu_test WHICH)
    kernel(${WHICH} DISPLAY ${ARGN})
    get_filename_component(NAME ${KERNEL_FILE} NAME)
    set(CELL ${CELL_OF_${WHICH}})
    set(SYSTEM ${SYSTEM_OF_${CELL}})
    set(OF ${BUILD}/${SYSTEM})
    set(ON ${OF}/disk.img)
    set(BOOTS whole)
    if("ROM" IN_LIST ARGN)              # it starts from the disk, and compiles its desktop and each application picked from there:
        set(OF ${OF}/boot)
        set(ON ${OF}/desk.img)
        set(BOOTS boot)                 # it is to say what it compiles, and its screen to show it
    endif()
    add_test(NAME qemu-${NAME}
             COMMAND ${WITH} --unset=DISK SCALE=1
                     $<TARGET_FILE:guitest> ${KERNEL_FILE}.elf ${OF}/nuc.hex ${ON} ${PICTURES} ${PICTURE} forth
                     ${KB}/screens-${NAME} ${BOOTS} ${QEMU_${CELL}}
             WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
    set_tests_properties(qemu-${NAME} PROPERTIES TIMEOUT ${QEMU_TEST_SECONDS})
    set_property(GLOBAL APPEND PROPERTY SCREENS ${KB}/screens-${NAME})
    needs(qemu-${NAME} kernel-${NAME} guitest kernel-screens machine-${SYSTEM} boot-system-${SYSTEM} picture pictures)
endfunction()
kernel_test(hexaforth)
kernel_test(hexaforth-fast)

# Each kernel on QEMU at its serial console, and what is typed there
# compared with what vm.c prints for the same text (baremetal/console.c).
# The text ends with `bye`, which halts the machine, and is to end QEMU too.
#
#   console-KERNEL    the image in memory and no disk: test/console.fs.  A
#                     machine runs its other tasks while it waits for a
#                     character, and vm.c never waits without one (MODEL.md,
#                     The ports), so that text counts a task's turns only
#                     within a line.  rtl/session.fs counts them from one
#                     line to the next, which is not the same here
#   waits-KERNEL      that difference: a task prints while the machine is at
#                     its prompt with nothing typed (test/waits.fs)
#   traps-KERNEL      a kernel built with STRICT stops at a store into its
#                     ROM, prints where, and turns its power off
#                     (test/traps.fs)
#   clock-KERNEL      its clock, read several times, against the host's
#                     (test/clock.fs)
#   console-hexaforth-thumb-boot
#                     the ROM alone: the machine reads its image from the
#                     first disk and compiles the desktop from the source
#                     there.  test/disks.fs then writes a block and reads it
#                     back, and reads the second disk.  The reference VM
#                     starts from the same disks, but for the driver in the
#                     first one's ROM: the machine's boot disk, and
#                     test/second/'s disk.  What is written to QEMU's is not
#                     kept (snapshot)
#
# console_test(TEST KERNEL TYPED PRINTED ...) is one of them: TYPED is the
# text, a file of test/, and PRINTED is what vm.c prints for it.
#
#   TOLD OPTION...    how the kernel is built (kernel)
#   DISKS ARG...      the disks, as QEMU is given them
#   NEEDS TARGET...   what makes PRINTED and the disks
tool(console baremetal/console.c)
function(console_test TEST WHICH TYPED PRINTED)
    cmake_parse_arguments(IS "" "" "TOLD;DISKS;NEEDS" ${ARGN})
    kernel(${WHICH} ${IS_TOLD})
    get_filename_component(NAME ${KERNEL_FILE} NAME)
    add_test(NAME ${TEST}
             COMMAND console ${PRINTED} ${KB}/${TEST}.sent ${CMAKE_SOURCE_DIR}/test/${TYPED}
                     ${QEMU_${CELL_OF_${WHICH}}} -nographic -monitor none -serial stdio ${IS_DISKS}
                     -kernel ${KERNEL_FILE}.elf)
    needs(${TEST} console kernel-${NAME} ${IS_NEEDS})
endfunction()
function(waits_test WHICH)
    kernel(${WHICH} ${ARGN})
    get_filename_component(NAME ${KERNEL_FILE} NAME)
    add_test(NAME waits-${WHICH}
             COMMAND console --waits "***" ${KB}/waits-${WHICH}.sent ${CMAKE_SOURCE_DIR}/test/waits.fs
                     ${QEMU_${CELL_OF_${WHICH}}} -nographic -monitor none -serial stdio -kernel ${KERNEL_FILE}.elf)
    needs(waits-${WHICH} console kernel-${NAME})
endfunction()
function(traps_test WHICH)
    kernel(${WHICH} STRICT)
    get_filename_component(NAME ${KERNEL_FILE} NAME)
    add_test(NAME traps-${WHICH}
             COMMAND console --traps ${KB}/traps-${WHICH}.sent ${CMAKE_SOURCE_DIR}/test/traps.fs
                     ${QEMU_${CELL_OF_${WHICH}}} -nographic -monitor none -serial stdio -kernel ${KERNEL_FILE}.elf)
    needs(traps-${WHICH} console kernel-${NAME})
endfunction()
function(clock_test WHICH)
    kernel(${WHICH} ${ARGN})
    get_filename_component(NAME ${KERNEL_FILE} NAME)
    add_test(NAME clock-${WHICH}
             COMMAND console --clock ${CELL_OF_${WHICH}} ${KB}/clock-${WHICH}.sent ${CMAKE_SOURCE_DIR}/test/clock.fs
                     ${QEMU_${CELL_OF_${WHICH}}} -nographic -monitor none -serial stdio -kernel ${KERNEL_FILE}.elf)
    needs(clock-${WHICH} console kernel-${NAME})
endfunction()
foreach(CELL 64 16)
    if(NOT CELL IN_LIST MACHINES)
        continue()
    endif()
    set(SYSTEM ${SYSTEM_OF_${CELL}})
    add_custom_command(
            OUTPUT            ${KB}/console-${CELL}.out
            COMMAND           hexaforth ${BUILD}/${SYSTEM}/nuc.hex < ${CMAKE_SOURCE_DIR}/test/console.fs
                                > ${KB}/console-${CELL}.out
            DEPENDS           hexaforth machine-${SYSTEM} ${BUILD}/${SYSTEM}/nuc.hex test/console.fs)
    add_custom_target(console-printed-${CELL} DEPENDS ${KB}/console-${CELL}.out)
endforeach()
console_test(console-hexaforth hexaforth console.fs ${KB}/console-64.out
             TOLD STRICT NEEDS console-printed-64)
console_test(console-hexaforth-fast hexaforth-fast console.fs ${KB}/console-64.out
             NEEDS console-printed-64)
waits_test(hexaforth STRICT)
waits_test(hexaforth-fast)
traps_test(hexaforth)
clock_test(hexaforth STRICT)
clock_test(hexaforth-fast)

# run-16 boots the 16-bit kernel from its ROM at its console, with the disks
# of console-hexaforth-thumb-boot, and `bye` ends it.
if(16 IN_LIST MACHINES)
    kernel_test(hexaforth-thumb)
    console_test(console-hexaforth-thumb hexaforth-thumb console.fs ${KB}/console-16.out
                 TOLD STRICT NEEDS console-printed-16)
    waits_test(hexaforth-thumb STRICT)
    traps_test(hexaforth-thumb)
    clock_test(hexaforth-thumb STRICT)

    set(DISKS_16 -global virtio-mmio.force-legacy=false)
    set(PLACE 0)
    foreach(IMG ${BUILD}/virt-16/boot/apps.img ${BUILD}/16/second.img)
        list(APPEND DISKS_16 -drive file=${IMG},if=none,format=raw,id=hd${PLACE},snapshot=on
                             -device virtio-blk-device,drive=hd${PLACE},bus=virtio-mmio-bus.${PLACE})
        math(EXPR PLACE "${PLACE} + 1")
    endforeach()
    add_custom_command(
            OUTPUT            ${KB}/console-16-boot.out
            COMMAND           ${COPY} ${BUILD}/16/boot/apps.img ${KB}/console-16.img
            COMMAND           hexaforth ${BUILD}/16/boot/nuc.hex ${KB}/console-16.img,${BUILD}/16/second.img
                                < ${CMAKE_SOURCE_DIR}/test/disks.fs > ${KB}/console-16-boot.out
            DEPENDS           hexaforth machine-16 boot-system-16 ${BUILD}/16/boot/nuc.hex
                              ${BUILD}/16/boot/apps.img ${BUILD}/16/second.img test/disks.fs)
    add_custom_target(console-printed-16-boot DEPENDS ${KB}/console-16-boot.out)
    console_test(console-hexaforth-thumb-boot hexaforth-thumb disks.fs ${KB}/console-16-boot.out
                 TOLD STRICT ROM
                 DISKS ${DISKS_16}
                 NEEDS console-printed-16-boot boot-system-virt-16)

    kernel(hexaforth-thumb STRICT ROM)
    report(run-16
            COMMAND           ${QEMU_16} -nographic ${DISKS_16} -kernel ${KERNEL_FILE}.elf
            USES_TERMINAL)
endif()
qemu_test(hexaforth STRICT)
qemu_test(hexaforth STRICT ROM)
qemu_test(hexaforth-fast ROM)
if(16 IN_LIST MACHINES)
    qemu_test(hexaforth-thumb STRICT ROM)
endif()
get_property(SCREENS GLOBAL PROPERTY SCREENS)
add_custom_target(kernel-screens
        COMMAND           ${MKDIR} ${SCREENS})

# The kernel that is said when CMake is run, and what is done with it.
set(SAID)
if(STRICT)
    list(APPEND SAID STRICT)
endif()
if(MIPS)
    list(APPEND SAID MIPS ${MIPS})
endif()
set(SLOW)
if(DISK)
    times(RATE ${DISK} 1024)
    set(SLOW ",throttling.bps-read=${RATE},throttling.bps-write=${RATE}")
endif()
# QEMU is run where CMake builds: a file its monitor is told to write is
# written there.
set(QEMU_AT WORKING_DIRECTORY ${CMAKE_BINARY_DIR})

kernel(${KERNEL} ${SAID})
report(run
        COMMAND           ${QEMU_64} -nographic -kernel ${KERNEL_FILE}.elf
        ${QEMU_AT}
        USES_TERMINAL)
report(size
        COMMAND           kernel_size ${KERNEL_FILE}.symbols ${KERNEL_FILE}.bin > ${KERNEL_FILE}.size.txt
        COMMAND           ${CAT} ${KERNEL_FILE}.size.txt
        COMMAND           ${KEEP} size ${KERNEL_FILE}.bin ${KERNEL_FILE}.size.txt)

# The desktop on QEMU with a display: the target NAME boots the kernel last
# said (kernel) with a disk, the pictures' disk, the games' disk, the
# demos' disk, a keyboard and a pointer.
# The disk is its own, a copy of FROM: it is made of that when that is made
# again, and is otherwise as the desktop left it.  The machine's disks are
# its block devices in the order of their places (forth/virt-disk.fs), so
# each is said its place: the disk it is given or starts from in the first,
# and the pictures', the games' and the demos', which nothing writes to, in
# the next.
set(SLOW_READ)
if(DISK)
    set(SLOW_READ ",throttling.bps-read=${RATE}")
endif()
function(desktop_shown NAME CELL FROM)
    owner(MAKES_IT ${FROM})
    add_custom_command(
            OUTPUT            ${KB}/${NAME}.img
            COMMAND           ${COPY} ${FROM} ${KB}/${NAME}.img
            DEPENDS           ${MAKES_IT} ${FROM})
    report(${NAME}
            COMMAND           ${QEMU_${CELL}} -m 256 -serial mon:stdio -device ramfb -global virtio-mmio.force-legacy=false
                                -drive "file=${KB}/${NAME}.img,if=none,format=raw,id=hd0${SLOW}"
                                -device virtio-blk-device,drive=hd0,bus=virtio-mmio-bus.0
                                -drive "file=${PICTURES},if=none,format=raw,id=hd1,readonly=on${SLOW_READ}"
                                -device virtio-blk-device,drive=hd1,bus=virtio-mmio-bus.1
                                -drive "file=${GAMES},if=none,format=raw,id=hd2,readonly=on${SLOW_READ}"
                                -device virtio-blk-device,drive=hd2,bus=virtio-mmio-bus.2
                                -drive "file=${DEMOS},if=none,format=raw,id=hd3,readonly=on${SLOW_READ}"
                                -device virtio-blk-device,drive=hd3,bus=virtio-mmio-bus.3
                                -device virtio-keyboard-device -device virtio-tablet-device
                                -kernel ${KERNEL_FILE}.elf
            DEPENDS           ${KB}/${NAME}.img
            ${QEMU_AT}
            USES_TERMINAL
            VERBATIM)
endfunction()
kernel(${KERNEL} DISPLAY SCALE ${SCALE} ${SAID})
desktop_shown(demo 64 ${OF_KERNEL}/disk.img)

# demo-boot is the same machine with nothing in its memory but the kernel's
# ROM: it reads its image from the disk, compiles the desktop from its
# source there, saying on the screen what it is at, and opens it.  It
# compiles each application when it is picked from the menu (doc/boot.md).
kernel(${KERNEL} DISPLAY SCALE ${SCALE} ROM ${SAID})
desktop_shown(demo-boot 64 ${OF_KERNEL}/boot/desk.img)

# demo-16 and demo-boot-16 are the same two of the machine with 16-bit cells.
if(16 IN_LIST MACHINES)
    kernel(hexaforth-thumb DISPLAY SCALE ${SCALE} ${SAID})
    desktop_shown(demo-16 16 ${BUILD}/virt-16/disk.img)
    kernel(hexaforth-thumb DISPLAY SCALE ${SCALE} ROM ${SAID})
    desktop_shown(demo-boot-16 16 ${BUILD}/virt-16/boot/desk.img)
endif()

set(STRICTLY)
if(STRICT)
    set(STRICTLY STRICT)
endif()
kernel(${KERNEL} DISPLAY SCALE ${SCALE} ${STRICTLY})
report(demo-test
        COMMAND           ${MKDIR} ${KB}/screens
        COMMAND           ${WITH} --unset=DISK SCALE=${SCALE}
                            $<TARGET_FILE:guitest> ${KERNEL_FILE}.elf ${OF_KERNEL}/nuc.hex ${OF_KERNEL}/disk.img
                            ${PICTURES} ${PICTURE} forth ${KB}/screens whole ${QEMU_64})

set(HELD)
if(MIPS)
    set(HELD MIPS ${MIPS})
endif()
kernel(${KERNEL} DISPLAY ${HELD})
# demo-time runs three times, with a different picture on the disk each
# time: the Mandrill, its grays, and its grays at half size.  The gray
# files are smaller to read, and dither to the same bitmaps as the Mandrill
# at full and half size.  Each run's files are in build/kernel/timed-PIC.
set(TIMES)
set(TIMED_DISKS)
foreach(PIC colour gray small)
    set(PICTURES_OF ${PICTURES})
    set(FROM ${PICTURE})
    if(PIC STREQUAL "gray")
        set(FROM ${GRAYS})
    elseif(PIC STREQUAL "small")
        set(FROM ${SMALL})
    endif()
    if(NOT PIC STREQUAL "colour")           # a pictures' disk with that one on it, under the label the viewer asks for
        set(PICTURES_OF ${KB}/pictures-${PIC}.img)
        pictures_disk(${PICTURES_OF} ${FROM})
    endif()
    list(APPEND TIMES
         COMMAND ${MKDIR} ${KB}/timed-${PIC}
         COMMAND ${ECHO} "${PIC}: ${FROM}"
         COMMAND ${WITH} DISK=${DISK}
                 $<TARGET_FILE:desktime> ${KERNEL_FILE}.elf ${KERNEL_FILE}.symbols ${OF_KERNEL}/disk.img
                 ${PICTURES_OF} ${FROM} forth ${OF_KERNEL}/nuc.tables ${KB}/timed-${PIC} 600 ${QEMU_64})
    list(APPEND TIMED_DISKS ${PICTURES_OF})
endforeach()
report(demo-time ${TIMES}
        DEPENDS           ${TIMED_DISKS})

# The kernel that counts: nothing reads its counts, and the target
# kernel-hexaforth-profile still builds it.
kernel(hexaforth PROFILE)

endif()
