#
# The Verilog: rtl/hexaforth.v, the CPU; rtl/hf_mem.v, the memory; and
# rtl/soc.v, the two together.  Verilator makes a program of each with its
# test bench: tb (rtl/tb.cpp), the CPU with a plain memory; tb_soc, the
# whole system with the nucleus in its memory; and tb_mem, the memory by
# itself.  Everything made is in build/rtl/, with a directory for each way
# the CPU is built (c64, c32-lat2, c64-lat2-krom).
#
# A way it is built is the bits of its cell; LAT, the cycles after it is
# asked for that what the memory read is back, 1 or 2; and whether the
# kernel is in a ROM.  Its memory is what RTL_MEMORY says, or as much of
# that as a cell of 16 bits reaches.
#
# The nucleus the tests run is the one for the machine vm_constants.h
# gives a cell of that size when nothing else is said (default-32; with
# the default machine's cell it is the default machine: default_machine,
# cmake/machines.cmake), and what the Verilog does is compared with what
# vm.c does of that machine.
#
#   check       on each way: the cases difftest_dump writes, each with what
#               vm.c left of it, run on the CPU; and a session typed at the
#               nucleus on vm.c, on the CPU and on the whole system, which
#               are to send the same (test/session_test.c).  The clock of
#               the whole system, read many times and compared with the
#               cycles run (rtl/clock.fs, rtl/tb_soc.cpp).  And the memory,
#               against a model of it
#   synth       synthesises the system for an ECP5 FPGA, and says how big
#               it is and how fast its clock can go.  It wants yosys and
#               nextpnr-ecp5; SYNTH_CELL, SYNTH_ADDR (the log2 of memory's
#               cells: as much as a CPU is tested with if it is not said),
#               SYNTH_LAT and SYNTH_KROM
#               say what of
#
set(RB ${BUILD}/rtl)
set(RTL ${CMAKE_SOURCE_DIR}/rtl)
# The log2 of the bytes of memory a CPU is tested with: 256KB, which the
# machines of 64 and 32 bits are to fit in.  Their display starts at byte
# $20000 and what is given out is after it, and the machine of 64 bits is
# given some as it starts (the screen's port).  With 128KB that was a store
# outside memory, to a cell that happened to be free.
set(RTL_MEMORY 18)
# The cycles in a millisecond of the clock of a CPU that is tested or timed:
# those of 1.2 MHz.
set(RTL_MSEC 1200)
set(RTL_NATIVE_CFLAGS "")
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$")
    set(RTL_NATIVE_CFLAGS -CFLAGS "-mcpu=native")
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
    set(RTL_NATIVE_CFLAGS -CFLAGS "-march=native")
endif()
set(VERILATED ${VERILATOR} -Wall -Wno-UNUSED -Wno-DECLFILENAME -Wno-PINCONNECTEMPTY -Wno-WIDTH -O3
                        --output-split 0
                        -MAKEFLAGS "OPT_FAST=-O3 OPT_GLOBAL=-O3"
                        ${RTL_NATIVE_CFLAGS} -CFLAGS "-flto" -LDFLAGS "-flto"
                        --x-assign fast --x-initial fast)

# The log2 of the number of cells in that much memory, for a cell of the
# given size.  It is at most what an address, which is a cell, can reach.
function(cells_of RESULT BYTES_LOG2 CELL)
    math(EXPR BYTES "${CELL} / 8")
    while(BYTES GREATER 1)
        math(EXPR BYTES "${BYTES} / 2")
        math(EXPR BYTES_LOG2 "${BYTES_LOG2} - 1")
    endwhile()
    if(BYTES_LOG2 GREATER CELL)
        set(BYTES_LOG2 ${CELL})
    endif()
    set(${RESULT} ${BYTES_LOG2} PARENT_SCOPE)
endfunction()

# What makes an image into what the Verilog's memory is loaded from, and
# the kernel's ROM (util/memimage.c): memimage IMAGE.hex OUTDIR ADDR_BITS,
# the cell being the image's machine's and the memory as much as is said.
tool(memimage util/memimage.c util/image.c)

# The CPU with a plain memory and its test bench, in a directory (tb): of
# a cell, the log2 of its memory's cells, and LAT.
function(verilog_cpu B CELL ADDR LAT)
    add_custom_command(
            OUTPUT            ${B}/tb
            COMMAND           ${MKDIR} ${B}
            COMMAND           ${VERILATED} -CFLAGS "-DW=${CELL} -DAB=${ADDR} -DLAT=${LAT} -DMSEC=${RTL_MSEC}"
                                --cc hexaforth.v -GW=${CELL} -GLAT=${LAT}
                                --exe ${RTL}/tb.cpp --Mdir ${B}/cpu -o ../tb --build -j 4 > ${B}/tb.log 2>&1
            WORKING_DIRECTORY ${RTL}
            COMMENT           "The Verilog CPU in ${B} (what Verilator says is in its tb.log)"
            DEPENDS           rtl/hexaforth.v rtl/tb.cpp
            VERBATIM)
endfunction()

# What is the same for every way a CPU of one cell is built: the machine,
# the cases, and what vm.c sent when the session was typed at it.
function(verilog_cell CELL)
    default_machine(M ${CELL})
    add_custom_command(
            OUTPUT            ${RB}/cases-${CELL}.bin
            COMMAND           ${MKDIR} ${RB}
            COMMAND           difftest_dump ${RB}/cases-${CELL}.bin ${CELL}
            DEPENDS           difftest_dump)
    add_custom_command(
            OUTPUT            ${RB}/session-${CELL}.out
            COMMAND           ${MKDIR} ${RB}
            COMMAND           hexaforth ${BUILD}/${M}/nuc.hex < ${RTL}/session.fs > ${RB}/session-${CELL}.out
            DEPENDS           hexaforth machine-${M} ${BUILD}/${M}/nuc.hex rtl/session.fs)
    add_custom_target(verilog-${CELL} DEPENDS ${RB}/cases-${CELL}.bin ${RB}/session-${CELL}.out)
endfunction()

set(SOC_VERILOG soc.v hexaforth.v hf_mem.v hf_video.v
                hf_ring_tap.v hf_ring_host.v hf_ring_term.v
                hf_ring_disk.v hf_ring_kbd.v hf_ring_mouse.v)
set(SOC_RTL_DEPENDS rtl/soc.v rtl/hexaforth.v rtl/hf_mem.v rtl/hf_video.v
                    rtl/hf_ring_tap.v rtl/hf_ring_host.v rtl/hf_ring_term.v
                    rtl/hf_ring_disk.v rtl/hf_ring_kbd.v rtl/hf_ring_mouse.v)

set(SOC_ULA_VERILOG soc_ula.v ula_slice4.v ula_ctrl.v ttl_parts.v
                    ula_video.v ula_ring_host.v ula_hf8_ctl.v ula_hf8_dp.v ula_ring_io.v)
set(SOC_ULA_DEPENDS rtl/soc_ula.v rtl/ula_slice4.v rtl/ula_ctrl.v rtl/ttl_parts.v
                    rtl/ula_video.v rtl/ula_ring_host.v rtl/ula_hf8_ctl.v rtl/ula_hf8_dp.v rtl/ula_ring_io.v)

# A way the CPU is built, and its tests.
function(verilog CELL LAT)                              # and KROM, if the kernel is in a ROM
    set(NAME c${CELL})
    if(NOT LAT EQUAL 1)
        string(APPEND NAME -lat${LAT})
    endif()
    set(KROM)
    if("${ARGN}" STREQUAL "KROM")
        string(APPEND NAME -krom)
        set(KROM +define+HF_KROM -I${RB}/${NAME})
    endif()
    set(B ${RB}/${NAME})
    default_machine(M ${CELL})
    set(NUC ${BUILD}/${M}/nuc.hex)
    cells_of(ADDR ${RTL_MEMORY} ${CELL})
    set(TOLD -CFLAGS "-DW=${CELL} -DAB=${ADDR} -DLAT=${LAT} -DMSEC=${RTL_MSEC}")

    verilog_cpu(${B} ${CELL} ${ADDR} ${LAT})
    add_custom_command(
            OUTPUT            ${B}/tb_soc ${B}/mem.hex
            COMMAND           ${MKDIR} ${B}
            COMMAND           memimage ${NUC} ${B} ${ADDR}
            COMMAND           ${VERILATED} ${TOLD} --cc ${SOC_VERILOG} --top-module soc
                                -GW=${CELL} -GAB=${ADDR} -GLAT=${LAT} -GMSEC=${RTL_MSEC} -GINPUT=0 "-GINIT=\"${B}/mem.hex\"" ${KROM}
                                --exe ${RTL}/tb_soc.cpp --Mdir ${B}/soc -o ../tb_soc --build -j 4 > ${B}/tb_soc.log 2>&1
            WORKING_DIRECTORY ${RTL}
            COMMENT           "The Verilog system ${NAME} (what Verilator says is in ${B}/tb_soc.log)"
            DEPENDS           ${SOC_RTL_DEPENDS} rtl/tb_soc.cpp
                              memimage verilog-${CELL} ${NUC}
            VERBATIM)
    add_custom_command(
            OUTPUT            ${B}/cpu.out ${B}/cpu.err
            COMMAND           ${B}/tb run ${NUC} < ${RTL}/session.fs > ${B}/cpu.out 2> ${B}/cpu.err
            DEPENDS           ${B}/tb verilog-${CELL} ${NUC} rtl/session.fs)
    # The system reads its memory from mem.hex when it is run, so what it
    # sent is of that image as much as of the program: Verilator leaves a
    # program it has no need to make again as old as it was.
    add_custom_command(
            OUTPUT            ${B}/soc.out ${B}/soc.err
            COMMAND           ${B}/tb_soc < ${RTL}/session.fs > ${B}/soc.out 2> ${B}/soc.err
            DEPENDS           ${B}/tb_soc ${B}/mem.hex rtl/session.fs)
    add_custom_target(verilog-${NAME} DEPENDS ${B}/tb ${B}/tb_soc ${B}/cpu.out ${B}/soc.out)

    # What a way is tested with is all the target verilog-NAME's: the CPU
    # and the system, the cases, and what each sent of the session.
    add_test(NAME verilog-cases-${NAME} COMMAND ${B}/tb cases ${RB}/cases-${CELL}.bin)
    needs(verilog-cases-${NAME} verilog-${NAME})
    add_test(NAME verilog-session-${NAME}
             COMMAND session_test ${RB}/session-${CELL}.out ${B}/cpu.out ${B}/soc.out ${B}/cpu.err)
    needs(verilog-session-${NAME} verilog-${NAME} session_test)
    add_test(NAME verilog-clock-${NAME} COMMAND ${B}/tb_soc clock ${RTL}/clock.fs)
    needs(verilog-clock-${NAME} verilog-${NAME})
endfunction()

tool(session_test test/session_test.c)
foreach(CELL 64 32 16)
    verilog_cell(${CELL})
    verilog(${CELL} 1)
    verilog(${CELL} 2)
endforeach()
verilog(64 2 KROM)

# Differential verification of the bit-sliced 40-pin ULA CPU (W/4 copies of
# rtl/ula_slice4.v + 1 copy of rtl/ula_ctrl.v + discrete 2148 stack SRAMs and
# 74LS193 counters in rtl/ttl_parts.v) across all 8,000 instruction test cases
# and typed Forth sessions at 16, 32 and 64 bits.
function(verilog_ula_cpu CELL)
    set(NAME ula-c${CELL})
    set(B ${RB}/${NAME})
    default_machine(M ${CELL})
    set(NUC ${BUILD}/${M}/nuc.hex)
    cells_of(ADDR ${RTL_MEMORY} ${CELL})
    add_custom_command(
            OUTPUT            ${B}/tb_ula
            COMMAND           ${MKDIR} ${B}
            COMMAND           ${VERILATED} -CFLAGS "-DW=${CELL} -DAB=${ADDR} -DMSEC=${RTL_MSEC}"
                                --cc ula_slice4.v ula_ctrl.v ttl_parts.v --top-module ula_test_board -GW=${CELL}
                                --exe ${RTL}/tb_ula.cpp --Mdir ${B}/cpu -o ../tb_ula --build -j 4 > ${B}/tb_ula.log 2>&1
            WORKING_DIRECTORY ${RTL}
            COMMENT           "The 40-pin bit-slice ULA CPU ${NAME} (${B}/tb_ula.log)"
            DEPENDS           rtl/ula_slice4.v rtl/ula_ctrl.v rtl/ttl_parts.v rtl/tb_ula.cpp
            VERBATIM)
    add_custom_command(
            OUTPUT            ${B}/cpu.out ${B}/cpu.err
            COMMAND           ${B}/tb_ula run ${NUC} < ${RTL}/session.fs > ${B}/cpu.out 2> ${B}/cpu.err
            DEPENDS           ${B}/tb_ula verilog-${CELL} ${NUC} rtl/session.fs)
    add_custom_target(verilog-${NAME} DEPENDS ${B}/tb_ula ${B}/cpu.out)

    add_test(NAME verilog-cases-${NAME} COMMAND ${B}/tb_ula cases ${RB}/cases-${CELL}.bin)
    needs(verilog-cases-${NAME} verilog-${NAME})
    add_test(NAME verilog-session-${NAME}
             COMMAND session_test ${RB}/session-${CELL}.out ${B}/cpu.out ${B}/cpu.out ${B}/cpu.err)
    needs(verilog-session-${NAME} verilog-${NAME} session_test)
endfunction()

foreach(CELL 64 32 16)
    verilog_ula_cpu(${CELL})
endforeach()

# Differential verification of the 40-pin nibble-serial 16-bit peripheral
# controller ULA (rtl/ula_periph.v + ttl_periph_mem) across all 8,194 16-bit
# instruction test cases and typed Forth sessions over its 8N1 UART GPIO pins.
if(16 IN_LIST MACHINES)
    set(B_PERIPH ${RB}/ula-periph)
    default_machine(M16 16)
    set(NUC16 ${BUILD}/${M16}/nuc.hex)
    image(${B_PERIPH}/rom
          SOURCE periph.fs
          WORDS ${WORDS_OF_${M16}}
          MAKES hex lst sizes shadows
          FROM ${CMAKE_SOURCE_DIR}/forth/periph.fs
          AFTER machine-${M16}
          IS "The universal 2KB peripheral controller ROM")
    add_custom_command(
            OUTPUT            ${B_PERIPH}/rom/mem.hex
            COMMAND           memimage --rom ${B_PERIPH}/rom/periph.hex ${B_PERIPH}/rom 10
            DEPENDS           memimage ${B_PERIPH}/rom/periph.hex)
    add_custom_target(periph-rom DEPENDS ${B_PERIPH}/rom/periph.hex ${B_PERIPH}/rom/mem.hex)
    owned(periph-rom ${B_PERIPH}/rom/periph.hex ${B_PERIPH}/rom/mem.hex)
    add_custom_command(
            OUTPUT            ${B_PERIPH}/tb_periph
            COMMAND           ${MKDIR} ${B_PERIPH}
            COMMAND           ${VERILATED} --cc ula_ring_tap2.v ula_periph.v ttl_parts.v
                                --top-module ula_periph_test_board
                                --exe ${RTL}/tb_periph.cpp --Mdir ${B_PERIPH}/cpu -o ../tb_periph --build -j 4 > ${B_PERIPH}/tb_periph.log 2>&1
            WORKING_DIRECTORY ${RTL}
            COMMENT           "The 40-pin nibble-serial peripheral controller ULA (${B_PERIPH}/tb_periph.log)"
            DEPENDS           rtl/ula_ring_tap2.v rtl/ula_periph.v rtl/ttl_parts.v rtl/tb_periph.cpp
            VERBATIM)
    add_custom_command(
            OUTPUT            ${B_PERIPH}/cpu.out ${B_PERIPH}/cpu.err
            COMMAND           ${B_PERIPH}/tb_periph run ${NUC16} < ${RTL}/session.fs > ${B_PERIPH}/cpu.out 2> ${B_PERIPH}/cpu.err
            DEPENDS           ${B_PERIPH}/tb_periph verilog-16 ${NUC16} rtl/session.fs)
    add_custom_command(
            OUTPUT            ${B_PERIPH}/tb_periph_rom
            COMMAND           ${MKDIR} ${B_PERIPH}
            COMMAND           ${VERILATED} --cc ula_ring_tap2.v ula_periph.v ttl_parts.v
                                --top-module ula_periph_ring_board
                                "-GROM_INIT=\"${B_PERIPH}/rom/mem.hex\""
                                --exe ${RTL}/tb_periph_rom.cpp --Mdir ${B_PERIPH}/rom_sim -o ../tb_periph_rom --build -j 4 > ${B_PERIPH}/tb_periph_rom.log 2>&1
            WORKING_DIRECTORY ${RTL}
            COMMENT           "The 4-station 40-pin peripheral ULA ring and hot-patch bench (${B_PERIPH}/tb_periph_rom.log)"
            DEPENDS           rtl/ula_ring_tap2.v rtl/ula_periph.v rtl/ttl_parts.v
                              rtl/tb_periph_rom.cpp periph-rom ${B_PERIPH}/rom/mem.hex
            VERBATIM)
    add_custom_target(verilog-ula-periph
                      DEPENDS ${B_PERIPH}/tb_periph ${B_PERIPH}/cpu.out
                              ${B_PERIPH}/tb_periph_rom periph-rom)

    add_test(NAME verilog-cases-ula-periph COMMAND ${B_PERIPH}/tb_periph cases ${RB}/cases-16.bin)
    needs(verilog-cases-ula-periph verilog-ula-periph)
    add_test(NAME verilog-session-ula-periph
             COMMAND session_test ${RB}/session-16.out ${B_PERIPH}/cpu.out ${B_PERIPH}/cpu.out ${B_PERIPH}/cpu.err)
    needs(verilog-session-ula-periph verilog-ula-periph session_test)
    add_test(NAME verilog-rom-ula-periph COMMAND ${B_PERIPH}/tb_periph_rom ${B_PERIPH}/rom/periph.lst)
    needs(verilog-rom-ula-periph verilog-ula-periph)

    set(B_HF8 ${RB}/ula-hf8)
    image(${B_HF8}/rom
          SOURCE periph8.fs
          WORDS ${WORDS_OF_${M16}}
          MAKES hex lst sizes shadows
          FROM ${CMAKE_SOURCE_DIR}/forth/periph8.fs
          AFTER machine-${M16}
          IS "The universal 2KB 8-bit peripheral station ROM")
    add_custom_command(
            OUTPUT            ${B_HF8}/rom/mem.hex
            COMMAND           memimage --rom ${B_HF8}/rom/periph8.hex ${B_HF8}/rom 10
            DEPENDS           memimage ${B_HF8}/rom/periph8.hex)
    add_custom_target(periph8-rom DEPENDS ${B_HF8}/rom/periph8.hex ${B_HF8}/rom/mem.hex)
    owned(periph8-rom ${B_HF8}/rom/periph8.hex ${B_HF8}/rom/mem.hex)
    add_custom_command(
            OUTPUT            ${B_HF8}/tb_station8_rom
            COMMAND           ${MKDIR} ${B_HF8}
            COMMAND           ${VERILATED} -CFLAGS "-DTOP_STATION8"
                                --cc ula_hf8_ctl.v ula_hf8_dp.v ula_ring_io.v ula_ring_tap2.v ula_periph.v ttl_parts.v
                                --top-module ula_station8_ring_board
                                "-GROM_INIT=\"${B_HF8}/rom/mem.hex\""
                                --exe ${RTL}/tb_periph_rom.cpp --Mdir ${B_HF8}/rom_sim -o ../tb_station8_rom --build -j 4 > ${B_HF8}/tb_station8_rom.log 2>&1
            WORKING_DIRECTORY ${RTL}
            COMMENT           "The 4-station 1979 ~950-gate 8-bit peripheral ULA ring bench (${B_HF8}/tb_station8_rom.log)"
            DEPENDS           rtl/ula_hf8_ctl.v rtl/ula_hf8_dp.v rtl/ula_ring_io.v
                              rtl/ula_ring_tap2.v rtl/ula_periph.v rtl/ttl_parts.v
                              rtl/tb_periph_rom.cpp periph8-rom ${B_HF8}/rom/mem.hex
            VERBATIM)
    add_custom_target(verilog-ula-hf8
                      DEPENDS ${B_HF8}/tb_station8_rom periph8-rom)
    add_test(NAME verilog-rom-ula-hf8 COMMAND ${B_HF8}/tb_station8_rom ${B_HF8}/rom/periph8.lst)
    needs(verilog-rom-ula-hf8 verilog-ula-hf8)
endif()

# Wire-level raster video scanout tests on each machine of util/machines
# that has a display: rtl/video.fs runs on vm.c and on soc.v, and tb_soc
# reconstructs the frame exclusively from hsync, vsync, vde and vid_px and
# compares every pixel with vm.c's framebuffer.
function(verilog_video NAME SINGLE)
    string(REGEX MATCH "CELL_BITS=([0-9]+)" HAS "${SIZES_OF_${NAME}}")
    set(CELL ${CMAKE_MATCH_1})
    string(REGEX MATCH "DISP_W=([0-9]+)" HAS "${SIZES_OF_${NAME}}")
    set(DW ${CMAKE_MATCH_1})
    if(NOT DW)
        return()
    endif()
    string(REGEX MATCH "DISP_H=([0-9]+)" HAS "${SIZES_OF_${NAME}}")
    set(DH ${CMAKE_MATCH_1})
    set(DBASE 0x8000)
    if("${SIZES_OF_${NAME}}" MATCHES "DISP_BASE=([^;]*)")
        set(DBASE ${CMAKE_MATCH_1})
    elseif(CELL EQUAL 64)
        set(DBASE 0x4000)
    endif()
    cells_of(ADDR ${RTL_MEMORY} ${CELL})
    set(TAG video-${NAME})
    if(SINGLE)
        string(APPEND TAG -sp)
    endif()
    set(B ${RB}/${TAG})
    set(NUC ${BUILD}/${NAME}/nuc.hex)
    set(TOLD -CFLAGS "-DW=${CELL} -DAB=${ADDR} -DLAT=1 -DMSEC=${RTL_MSEC} -DDISP_W=${DW} -DDISP_H=${DH} -DDISP_BASE=${DBASE}")

    add_custom_command(
            OUTPUT            ${B}/tb_soc ${B}/mem.hex ${B}/vm.mem
            COMMAND           ${MKDIR} ${B}
            COMMAND           memimage ${NUC} ${B} ${ADDR}
            COMMAND           hexaforth ${NUC} ${BUILD}/${NAME}/disk.img ${B}/vm.mem < ${RTL}/video.fs > ${B}/vm.out 2>&1
            COMMAND           ${VERILATED} ${TOLD} --cc ${SOC_VERILOG} --top-module soc
                                -GW=${CELL} -GAB=${ADDR} -GLAT=1 -GMSEC=${RTL_MSEC}
                                -GDISP_W=${DW} -GDISP_H=${DH} -GSINGLE_PORT=${SINGLE} -GINPUT=0
                                "-GINIT=\"${B}/mem.hex\""
                                --exe ${RTL}/tb_soc.cpp --Mdir ${B}/soc -o ../tb_soc --build -j 4 > ${B}/tb_soc.log 2>&1
            WORKING_DIRECTORY ${RTL}
            COMMENT           "The Verilog video system ${TAG} (what Verilator says is in ${B}/tb_soc.log)"
            DEPENDS           ${SOC_RTL_DEPENDS} rtl/tb_soc.cpp rtl/video.fs
                              memimage hexaforth machine-${NAME} ${NUC}
            VERBATIM)
    add_custom_target(verilog-${TAG} DEPENDS ${B}/tb_soc ${B}/mem.hex ${B}/vm.mem)
    add_test(NAME verilog-${TAG} COMMAND ${B}/tb_soc video ${RTL}/video.fs - ${B}/vm.mem)
    needs(verilog-${TAG} verilog-${TAG})
endfunction()

foreach(NAME ${MACHINES})
    verilog_video(${NAME} 0)
endforeach()
if(16 IN_LIST MACHINES)
    verilog_video(16 1)
endif()

# Systems whose 4KB ROM drives the 16-bit parcel ring's disk station
# (forth/ring-disk.fs): bare-ROM cold boot over the ring, diskless UART IPL
# over the ring terminal, PS/2 keyboard, 5-wire quadrature mouse and CRT
# scanout.
function(verilog_ring_boot SYS CELL SINGLE)
    if(NOT CELL IN_LIST MACHINES)
        return()
    endif()
    system(${SYS} ${CELL}
           SET ROM=ring-disk.fs
           AFTER machine-${CELL} ${BUILD}/${CELL}/nuc.hex)
    machine_made(${SYS})
    examined(examine-${SYS} ${BUILD}/${SYS})

    string(REGEX MATCH "DISP_W=([0-9]+)" HAS "${SIZES_OF_${CELL}}")
    set(DW ${CMAKE_MATCH_1})
    string(REGEX MATCH "DISP_H=([0-9]+)" HAS "${SIZES_OF_${CELL}}")
    set(DH ${CMAKE_MATCH_1})
    set(DBASE 0x8000)
    if(CELL EQUAL 64)
        set(DBASE 0x4000)
    endif()
    cells_of(ADDR ${RTL_MEMORY} ${CELL})
    set(B ${RB}/boot-${SYS})
    set(BOOT_NUC ${BUILD}/${SYS}/boot/nuc.hex)
    set(TOLD -CFLAGS "-DW=${CELL} -DAB=${ADDR} -DLAT=2 -DMSEC=${RTL_MSEC} -DDISP_W=${DW} -DDISP_H=${DH} -DDISP_BASE=${DBASE}")

    add_custom_command(
            OUTPUT            ${B}/tb_soc ${B}/mem.hex
            COMMAND           ${MKDIR} ${B}
            COMMAND           memimage --rom ${BOOT_NUC} ${B} ${ADDR}
            COMMAND           ${VERILATED} ${TOLD} --cc ${SOC_VERILOG} --top-module soc
                                -GW=${CELL} -GAB=${ADDR} -GLAT=2 -GMSEC=${RTL_MSEC}
                                -GDISP_W=${DW} -GDISP_H=${DH} -GSINGLE_PORT=${SINGLE}
                                "-GINIT=\"${B}/mem.hex\"" +define+HF_KROM -I${B}
                                --exe ${RTL}/tb_soc.cpp --Mdir ${B}/soc -o ../tb_soc --build -j 4 > ${B}/tb_soc.log 2>&1
            WORKING_DIRECTORY ${RTL}
            COMMENT           "The bare-ROM Verilog system ${SYS} (what Verilator says is in ${B}/tb_soc.log)"
            DEPENDS           ${SOC_RTL_DEPENDS} rtl/tb_soc.cpp
                              memimage boot-system-${SYS} ${BOOT_NUC}
            VERBATIM)
    add_custom_command(
            OUTPUT            ${B}/desk-test.img
            COMMAND           ${MKDIR} ${B}
            COMMAND           ${COPY} ${BUILD}/${SYS}/boot/desk.img ${B}/desk-test.img
            DEPENDS           boot-system-${SYS} ${BUILD}/${SYS}/boot/desk.img)
    add_custom_target(verilog-boot-${SYS}
                      DEPENDS ${B}/tb_soc ${B}/mem.hex ${B}/desk-test.img
                              ${BUILD}/${SYS}/boot/apps.ipl pictures ${PICTURES})

    add_test(NAME verilog-ipl-${SYS} COMMAND ${B}/tb_soc ipl ${BUILD}/${SYS}/boot/apps.ipl)
    needs(verilog-ipl-${SYS} verilog-boot-${SYS})
    add_test(NAME verilog-desktop-${SYS} COMMAND ${B}/tb_soc desktop ${B}/desk-test.img,${PICTURES})
    needs(verilog-desktop-${SYS} verilog-boot-${SYS})
endfunction()

verilog_ring_boot(ring 64 0)
verilog_ring_boot(ring-16 16 1)

# 1979 16-bit multiplexed-bus workstation board (rtl/soc_ula.v): 74S373
# transparent address latch, single-port 128KB main memory, <1,000-gate 40-pin
# CRT Video ULA (rtl/ula_video.v), <1,000-gate 40-pin 2-Bit Parcel Ring Host
# ULA (rtl/ula_ring_host.v), and <1,000-gate 8-bit peripheral stations.
function(verilog_ula_video TAG DIV_VAL MSEC_VAL ILV_VAL SPLIT_VAL NTSC_VAL)
    if(NOT 16 IN_LIST MACHINES)
        return()
    endif()
    set(B ${RB}/${TAG})
    set(NUC ${BUILD}/16/nuc.hex)
    set(TOLD -CFLAGS "-DTOP_ULA -DCLK_DIV=${DIV_VAL} -DW=16 -DAB=16 -DLAT=1 -DMSEC=${MSEC_VAL} -DDISP_W=512 -DDISP_H=342 -DDISP_BASE=0x8000")

    add_custom_command(
            OUTPUT            ${B}/tb_soc ${B}/mem.hex ${B}/vm.mem
            COMMAND           ${MKDIR} ${B}
            COMMAND           memimage ${NUC} ${B} 16
            COMMAND           hexaforth ${NUC} ${BUILD}/16/disk.img ${B}/vm.mem < ${RTL}/video.fs > ${B}/vm.out 2>&1
            COMMAND           ${VERILATED} ${TOLD} --cc ${SOC_ULA_VERILOG} --top-module soc_ula
                                -GAB=16 -GLAT=1 -GDIV=${DIV_VAL} -GBANK_ILV=${ILV_VAL} -GSPLIT_VRAM=${SPLIT_VAL} -GNTSC=${NTSC_VAL} -GMSEC=${MSEC_VAL} -GINPUT=0
                                "-GINIT=\"${B}/mem.hex\"" "-GPERIPH_ROM=\"${B_HF8}/rom/mem.hex\""
                                --exe ${RTL}/tb_soc.cpp --Mdir ${B}/soc -o ../tb_soc --build -j 4 > ${B}/tb_soc.log 2>&1
            WORKING_DIRECTORY ${RTL}
            COMMENT           "The 1979 ULA board ${TAG} (${B}/tb_soc.log)"
            DEPENDS           ${SOC_ULA_DEPENDS} rtl/tb_soc.cpp rtl/video.fs
                              memimage hexaforth machine-16 ${NUC}
                              periph8-rom ${B_HF8}/rom/mem.hex
            VERBATIM)
    add_custom_target(verilog-${TAG} DEPENDS ${B}/tb_soc ${B}/mem.hex ${B}/vm.mem)
    add_test(NAME verilog-${TAG} COMMAND ${B}/tb_soc video ${RTL}/video.fs - ${B}/vm.mem)
    needs(verilog-${TAG} verilog-${TAG})
endfunction()

if(16 IN_LIST MACHINES)
    verilog_ula_video(ula-video-16       4  3917 0 0 0)
    verilog_ula_video(ula-video-16-ilv4  4  3917 1 0 0)
    verilog_ula_video(ula-video-16-split 4  3917 1 1 0)
    verilog_ula_video(ula-video-16-ntsc  4  3580 1 1 1)
    verilog_ula_video(ula-video-16-div6  6  2611 0 0 0)
    verilog_ula_video(ula-video-16-div13 13 1205 0 0 0)
    add_test(NAME verilog-ula-clock-16 COMMAND ${RB}/ula-video-16-div13/tb_soc clock ${RTL}/clock.fs)
    needs(verilog-ula-clock-16 verilog-ula-video-16-div13)

    set(B_ULA_BOOT ${RB}/ula-boot-16)
    set(ULA_BOOT_NUC ${BUILD}/ring-16/boot/nuc.hex)
    set(TOLD_ULA_BOOT -CFLAGS "-DTOP_ULA -DCLK_DIV=4 -DW=16 -DAB=16 -DLAT=1 -DMSEC=3917 -DDISP_W=512 -DDISP_H=342 -DDISP_BASE=0x8000")
    add_custom_command(
            OUTPUT            ${B_ULA_BOOT}/tb_soc ${B_ULA_BOOT}/mem.hex
            COMMAND           ${MKDIR} ${B_ULA_BOOT}
            COMMAND           memimage --rom ${ULA_BOOT_NUC} ${B_ULA_BOOT} 16
            COMMAND           ${VERILATED} ${TOLD_ULA_BOOT} --cc ${SOC_ULA_VERILOG} --top-module soc_ula
                                -GAB=16 -GROM_CELLS=2048 -GLAT=1 -GDIV=4 -GBANK_ILV=1 -GSPLIT_VRAM=1 -GMSEC=3917 -GINPUT=1
                                "-GINIT=\"${B_ULA_BOOT}/mem.hex\"" "-GPERIPH_ROM=\"${B_HF8}/rom/mem.hex\""
                                --exe ${RTL}/tb_soc.cpp --Mdir ${B_ULA_BOOT}/soc -o ../tb_soc --build -j 4 > ${B_ULA_BOOT}/tb_soc.log 2>&1
            WORKING_DIRECTORY ${RTL}
            COMMENT           "The bare-ROM 1979 ULA board (${B_ULA_BOOT}/tb_soc.log)"
            DEPENDS           ${SOC_ULA_DEPENDS} rtl/tb_soc.cpp
                              memimage boot-system-ring-16 ${ULA_BOOT_NUC}
                              periph8-rom ${B_HF8}/rom/mem.hex
            VERBATIM)
    add_custom_command(
            OUTPUT            ${B_ULA_BOOT}/desk-test.img
            COMMAND           ${MKDIR} ${B_ULA_BOOT}
            COMMAND           ${COPY} ${BUILD}/ring-16/boot/desk.img ${B_ULA_BOOT}/desk-test.img
            DEPENDS           boot-system-ring-16 ${BUILD}/ring-16/boot/desk.img)
    add_custom_target(verilog-ula-boot-16
                      DEPENDS ${B_ULA_BOOT}/tb_soc ${B_ULA_BOOT}/mem.hex ${B_ULA_BOOT}/desk-test.img
                              ${BUILD}/ring-16/boot/apps.ipl pictures ${PICTURES})

    add_test(NAME verilog-ula-ipl-16 COMMAND ${B_ULA_BOOT}/tb_soc ipl ${BUILD}/ring-16/boot/apps.ipl)
    needs(verilog-ula-ipl-16 verilog-ula-boot-16)
    set_tests_properties(verilog-ula-ipl-16 PROPERTIES TIMEOUT 240)
    add_test(NAME verilog-ula-desktop-16 COMMAND ${B_ULA_BOOT}/tb_soc desktop ${B_ULA_BOOT}/desk-test.img,${PICTURES})
    needs(verilog-ula-desktop-16 verilog-ula-boot-16)
    set_tests_properties(verilog-ula-desktop-16 PROPERTIES TIMEOUT 240)
endif()

# Interactive SDL2 desktop on soc.v (rtl/tb_sdl.cpp), mirroring demo,
# demo-boot, demo-16 and demo-boot-16 on QEMU (cmake/kernels.cmake):
#
#   verilog-demo          the 64-bit desktop on soc.v, with its disks, PS/2
#                         keyboard, quadrature mouse and CRT raster scanout
#   verilog-demo-boot     the same, started with only the 4KB ROM in memory
#   verilog-demo-16       the 16-bit single-port desktop on soc.v (128KB,
#                         512 by 342 @ 60.15 Hz scanout)
#   verilog-demo-boot-16  the same, started with only the 4KB ROM in memory
#
# Takes DISK from cmake/kernels.cmake, plus RTL_SCALE (1 in logical window
# points, matching QEMU's SCALE=2 physical pixels on HiDPI displays) and
# RTL_MHZ (1.2 MHz by default; empty runs as fast as the host simulates).
set(RTL_SCALE 1 CACHE STRING "the window scale factor in logical points for verilog-demo")
set(RTL_MHZ 1.2 CACHE STRING "the MHz clock rate verilog-demo is held to; none, if it is said as nothing")
set(ULA_MHZ 3.9168 CACHE STRING "the MHz clock rate verilog-ula-demo is held to; none, if it is said as nothing")
set(ULA_PHOSPHOR "" CACHE STRING "the CRT phosphor model for verilog-ula-demo* (digital, p4, p39 or p3; empty uses digital on 370p60 and p4 on 525i)")
function(rtl_times RESULT NUMBER BY)
    if(NOT "${NUMBER}" MATCHES "^([0-9]*)\\.?([0-9]*)$")
        message(FATAL_ERROR "${NUMBER} is not a number")
    endif()
    set(U "${CMAKE_MATCH_1}")
    set(P "${CMAKE_MATCH_2}")
    string(LENGTH "${P}" DIGITS)
    set(OF 1)
    while(DIGITS GREATER 0)
        math(EXPR OF "${OF} * 10")
        math(EXPR DIGITS "${DIGITS} - 1")
    endwhile()
    foreach(WHICH U P)
        string(REGEX REPLACE "^0+" "" ${WHICH} "${${WHICH}}")
        if("${${WHICH}}" STREQUAL "")
            set(${WHICH} 0)
        endif()
    endforeach()
    math(EXPR IS "${U} * ${BY} + ${P} * ${BY} / ${OF}")
    set(${RESULT} ${IS} PARENT_SCOPE)
endfunction()

find_library(SDL2_LIB SDL2 PATHS ${BREW_PREFIX}/lib ${BREW_PREFIX}/opt/sdl2/lib)
if(SDL2_HEADER AND SDL2_LIB)
    set(SDL_MHZ_ARG 0)
    set(SDL_MSEC 4000)
    set(SDL_HZ 4000000)
    if(RTL_MHZ)
        set(SDL_MHZ_ARG ${RTL_MHZ})
        rtl_times(SDL_MSEC ${RTL_MHZ} 1000)
        rtl_times(SDL_HZ ${RTL_MHZ} 1000000)
        if(SDL_MSEC LESS 1)
            set(SDL_MSEC 1)
        endif()
        if(SDL_HZ LESS 1000)
            set(SDL_HZ 1000)
        endif()
    endif()
    set(SDL_DISK_ARG 0)
    if(DISK)
        set(SDL_DISK_ARG ${DISK})
    endif()

    function(verilog_sdl_machine SYS CELL SINGLE)
        if(NOT CELL IN_LIST MACHINES)
            return()
        endif()
        string(REGEX MATCH "ADDR_BITS=([0-9]+)" HAS "${SIZES_OF_${CELL}}")
        set(ADDR ${CMAKE_MATCH_1})
        string(REGEX MATCH "DISP_W=([0-9]+)" HAS "${SIZES_OF_${CELL}}")
        set(DW ${CMAKE_MATCH_1})
        string(REGEX MATCH "DISP_H=([0-9]+)" HAS "${SIZES_OF_${CELL}}")
        set(DH ${CMAKE_MATCH_1})
        set(DOT_HZ 34560000)
        if(CELL EQUAL 16)
            set(DOT_HZ 15667200)
        endif()
        set(MUX 0)
        if(SINGLE AND SDL_HZ LESS_EQUAL 1500000)
            set(MUX 1)
        endif()
        set(B ${RB}/sdl-${SYS})
        set(TOLD -CFLAGS "-I${SDL2_HEADER} -DW=${CELL} -DAB=${ADDR} -DLAT=1 -DMSEC=${SDL_MSEC} -DDISP_W=${DW} -DDISP_H=${DH}"
                 -LDFLAGS "${SDL2_LIB}")
        add_custom_command(
                OUTPUT            ${B}/tb_sdl
                COMMAND           ${MKDIR} ${B}
                COMMAND           ${VERILATED} ${TOLD} --cc ${RTL}/tb_sdl.vlt ${SOC_VERILOG} --top-module soc
                                    -GW=${CELL} -GAB=${ADDR} -GLAT=1 -GMSEC=${SDL_MSEC}
                                    -GDISP_W=${DW} -GDISP_H=${DH} -GSINGLE_PORT=${SINGLE} -GMUXED=${MUX}
                                    -GVNUM=${DOT_HZ} -GVDEN=${SDL_HZ} -GINPUT=1
                                    --exe ${RTL}/tb_sdl.cpp --Mdir ${B}/soc -o ../tb_sdl --build -j 4 > ${B}/tb_sdl.log 2>&1
                WORKING_DIRECTORY ${RTL}
                COMMENT           "The interactive SDL2 Verilog desktop ${SYS} (${B}/tb_sdl.log)"
                DEPENDS           ${SOC_RTL_DEPENDS} rtl/tb_sdl.vlt rtl/tb_sdl.cpp
                VERBATIM)
        add_custom_target(verilog-sdl-bin-${SYS} DEPENDS ${B}/tb_sdl)
    endfunction()

    function(verilog_desktop_shown NAME SYS IMAGE FROM)
        cmake_parse_arguments(IS "ROM" "" "" ${ARGN})
        set(B ${RB}/sdl-${SYS})
        if(NOT TARGET verilog-sdl-bin-${SYS})
            return()
        endif()
        owner(MAKES_FROM ${FROM})
        owner(MAKES_IMG ${IMAGE})
        add_custom_command(
                OUTPUT            ${RB}/${NAME}.img
                COMMAND           ${MKDIR} ${RB}
                COMMAND           ${COPY} ${FROM} ${RB}/${NAME}.img
                DEPENDS           ${MAKES_FROM} ${FROM})
        set(ROM_FLAG)
        if(IS_ROM)
            set(ROM_FLAG --rom)
        endif()
        set(PHOS_FLAG)
        if(SDL_PHOS_ARG)
            set(PHOS_FLAG --phosphor ${SDL_PHOS_ARG})
        endif()
        report(${NAME}
                COMMAND           ${B}/tb_sdl ${ROM_FLAG} ${PHOS_FLAG} --scale ${RTL_SCALE} --mhz ${SDL_MHZ_ARG} --disk ${SDL_DISK_ARG}
                                    ${IMAGE} "${RB}/${NAME}.img,${PICTURES},${GAMES}"
                DEPENDS           verilog-sdl-bin-${SYS} ${B}/tb_sdl ${MAKES_IMG} ${IMAGE}
                                  ${RB}/${NAME}.img pictures ${PICTURES} games ${GAMES}
                USES_TERMINAL
                VERBATIM)
    endfunction()

    verilog_sdl_machine(ring 64 0)
    verilog_sdl_machine(ring-16 16 1)

    verilog_desktop_shown(verilog-demo         ring    ${BUILD}/ring/nuc.hex         ${BUILD}/ring/disk.img)
    verilog_desktop_shown(verilog-demo-boot    ring    ${BUILD}/ring/boot/nuc.hex    ${BUILD}/ring/boot/desk.img ROM)
    verilog_desktop_shown(verilog-demo-16      ring-16 ${BUILD}/ring-16/nuc.hex      ${BUILD}/ring-16/disk.img)
    verilog_desktop_shown(verilog-demo-boot-16 ring-16 ${BUILD}/ring-16/boot/nuc.hex ${BUILD}/ring-16/boot/desk.img ROM)

    function(verilog_sdl_test NAME SYS CELL)
        if(NOT CELL IN_LIST MACHINES)
            return()
        endif()
        add_custom_command(
                OUTPUT            ${RB}/sdl-${SYS}/selftest.img
                COMMAND           ${MKDIR} ${RB}/sdl-${SYS}
                COMMAND           ${COPY} ${BUILD}/${SYS}/disk.img ${RB}/sdl-${SYS}/selftest.img
                DEPENDS           machine-${SYS} ${BUILD}/${SYS}/disk.img)
        add_custom_target(verilog-sdl-test-${CELL}
                          DEPENDS verilog-sdl-bin-${SYS} ${RB}/sdl-${SYS}/tb_sdl
                                  machine-${SYS} ${BUILD}/${SYS}/nuc.hex
                                  ${RB}/sdl-${SYS}/selftest.img pictures ${PICTURES})
        add_test(NAME ${NAME}
                 COMMAND ${WITH} SDL_VIDEODRIVER=dummy
                         ${RB}/sdl-${SYS}/tb_sdl --scale 1 --mhz 0 --disk 0 --selftest
                         ${BUILD}/${SYS}/nuc.hex "${RB}/sdl-${SYS}/selftest.img,${PICTURES}")
        needs(${NAME} verilog-sdl-test-${CELL})
    endfunction()

    verilog_sdl_test(verilog-sdl-64 ring    64)
    verilog_sdl_test(verilog-sdl-16 ring-16 16)

    if(16 IN_LIST MACHINES)
        set(ULA_SDL_DIV 4)
        set(ULA_SDL_MSEC 3917)
        set(ULA_SDL_MHZ 0)
        if(ULA_MHZ)
            set(ULA_SDL_MHZ ${ULA_MHZ})
            if("${ULA_MHZ}" STREQUAL "3.9168")
                set(ULA_SDL_MSEC 3917)
            else()
                rtl_times(ULA_SDL_MSEC ${ULA_MHZ} 1000)
            endif()
            if(ULA_SDL_MSEC LESS 1)
                set(ULA_SDL_MSEC 1)
            endif()
        endif()
        set(B_ULA_SDL ${RB}/sdl-ula-16)
        set(TOLD_ULA_SDL -CFLAGS "-DTOP_ULA -DCLK_DIV=${ULA_SDL_DIV} -I${SDL2_HEADER} -DW=16 -DAB=16 -DLAT=1 -DMSEC=${ULA_SDL_MSEC} -DDISP_W=512 -DDISP_H=342"
                         -LDFLAGS "${SDL2_LIB}")
        add_custom_command(
                OUTPUT            ${B_ULA_SDL}/tb_sdl
                COMMAND           ${MKDIR} ${B_ULA_SDL}
                COMMAND           ${VERILATED} ${TOLD_ULA_SDL} --cc ${RTL}/tb_sdl.vlt ${SOC_ULA_VERILOG} --top-module soc_ula
                                    -GAB=16 -GLAT=1 -GDIV=${ULA_SDL_DIV} -GBANK_ILV=1 -GSPLIT_VRAM=1 -GMSEC=${ULA_SDL_MSEC} -GINPUT=1
                                    "-GPERIPH_ROM=\"${B_HF8}/rom/mem.hex\""
                                    --exe ${RTL}/tb_sdl.cpp --Mdir ${B_ULA_SDL}/soc -o ../tb_sdl --build -j 4 > ${B_ULA_SDL}/tb_sdl.log 2>&1
                WORKING_DIRECTORY ${RTL}
                COMMENT           "The interactive SDL2 1979 ULA desktop (${B_ULA_SDL}/tb_sdl.log)"
                DEPENDS           ${SOC_ULA_DEPENDS} rtl/tb_sdl.vlt rtl/tb_sdl.cpp
                                  periph8-rom ${B_HF8}/rom/mem.hex
                VERBATIM)
        add_custom_target(verilog-sdl-bin-ula-16 DEPENDS ${B_ULA_SDL}/tb_sdl)

        set(SAVED_SDL_MHZ_ARG ${SDL_MHZ_ARG})
        set(SAVED_SDL_DISK_ARG ${SDL_DISK_ARG})
        set(SDL_MHZ_ARG ${ULA_SDL_MHZ})
        set(SDL_DISK_ARG 0)
        set(SDL_PHOS_ARG ${ULA_PHOSPHOR})
        verilog_desktop_shown(verilog-ula-demo-16      ula-16 ${BUILD}/ring-16/nuc.hex      ${BUILD}/ring-16/disk.img)
        verilog_desktop_shown(verilog-ula-demo-boot-16 ula-16 ${BUILD}/ring-16/boot/nuc.hex ${BUILD}/ring-16/boot/desk.img ROM)

        set(B_ULA_NTSC_SDL ${RB}/sdl-ula-ntsc-16)
        set(TOLD_ULA_NTSC_SDL -CFLAGS "-DTOP_ULA -DCLK_DIV=4 -I${SDL2_HEADER} -DW=16 -DAB=16 -DLAT=1 -DMSEC=3580 -DDISP_W=512 -DDISP_H=342"
                              -LDFLAGS "${SDL2_LIB}")
        add_custom_command(
                OUTPUT            ${B_ULA_NTSC_SDL}/tb_sdl
                COMMAND           ${MKDIR} ${B_ULA_NTSC_SDL}
                COMMAND           ${VERILATED} ${TOLD_ULA_NTSC_SDL} --cc ${RTL}/tb_sdl.vlt ${SOC_ULA_VERILOG} --top-module soc_ula
                                    -GAB=16 -GLAT=1 -GDIV=4 -GBANK_ILV=1 -GSPLIT_VRAM=1 -GNTSC=1 -GMSEC=3580 -GINPUT=1
                                    "-GPERIPH_ROM=\"${B_HF8}/rom/mem.hex\""
                                    --exe ${RTL}/tb_sdl.cpp --Mdir ${B_ULA_NTSC_SDL}/soc -o ../tb_sdl --build -j 4 > ${B_ULA_NTSC_SDL}/tb_sdl.log 2>&1
                WORKING_DIRECTORY ${RTL}
                COMMENT           "The interactive SDL2 1979 RS-170 525i NTSC ULA desktop (${B_ULA_NTSC_SDL}/tb_sdl.log)"
                DEPENDS           ${SOC_ULA_DEPENDS} rtl/tb_sdl.vlt rtl/tb_sdl.cpp
                                  periph8-rom ${B_HF8}/rom/mem.hex
                VERBATIM)
        add_custom_target(verilog-sdl-bin-ula-ntsc-16 DEPENDS ${B_ULA_NTSC_SDL}/tb_sdl)

        set(SDL_MHZ_ARG 3.5795)
        if(NOT ULA_MHZ)
            set(SDL_MHZ_ARG 0)
        endif()
        set(SDL_PHOS_ARG p4)
        if(ULA_PHOSPHOR)
            set(SDL_PHOS_ARG ${ULA_PHOSPHOR})
        endif()
        verilog_desktop_shown(verilog-ula-demo-ntsc-16      ula-ntsc-16 ${BUILD}/ring-16/nuc.hex      ${BUILD}/ring-16/disk.img)
        verilog_desktop_shown(verilog-ula-demo-boot-ntsc-16 ula-ntsc-16 ${BUILD}/ring-16/boot/nuc.hex ${BUILD}/ring-16/boot/desk.img ROM)
        set(SDL_PHOS_ARG)
        set(SDL_MHZ_ARG ${SAVED_SDL_MHZ_ARG})
        set(SDL_DISK_ARG ${SAVED_SDL_DISK_ARG})

        add_custom_command(
                OUTPUT            ${B_ULA_NTSC_SDL}/selftest.img
                COMMAND           ${MKDIR} ${B_ULA_NTSC_SDL}
                COMMAND           ${COPY} ${BUILD}/ring-16/disk.img ${B_ULA_NTSC_SDL}/selftest.img
                DEPENDS           machine-ring-16 ${BUILD}/ring-16/disk.img)
        add_custom_target(verilog-ula-sdl-test-ntsc-16
                          DEPENDS verilog-sdl-bin-ula-ntsc-16 ${B_ULA_NTSC_SDL}/tb_sdl
                                  machine-ring-16 ${BUILD}/ring-16/nuc.hex
                                  ${B_ULA_NTSC_SDL}/selftest.img pictures ${PICTURES})
        add_test(NAME verilog-ula-sdl-ntsc-16
                 COMMAND ${WITH} SDL_VIDEODRIVER=dummy
                         ${B_ULA_NTSC_SDL}/tb_sdl --scale 1 --mhz 0 --disk 0 --phosphor p4 --selftest
                         ${BUILD}/ring-16/nuc.hex "${B_ULA_NTSC_SDL}/selftest.img,${PICTURES}")
        needs(verilog-ula-sdl-ntsc-16 verilog-ula-sdl-test-ntsc-16)
        set_tests_properties(verilog-ula-sdl-ntsc-16 PROPERTIES TIMEOUT 240)

        add_custom_command(
                OUTPUT            ${B_ULA_SDL}/selftest.img
                COMMAND           ${MKDIR} ${B_ULA_SDL}
                COMMAND           ${COPY} ${BUILD}/ring-16/disk.img ${B_ULA_SDL}/selftest.img
                DEPENDS           machine-ring-16 ${BUILD}/ring-16/disk.img)
        add_custom_target(verilog-ula-sdl-test-16
                          DEPENDS verilog-sdl-bin-ula-16 ${B_ULA_SDL}/tb_sdl
                                  machine-ring-16 ${BUILD}/ring-16/nuc.hex
                                  ${B_ULA_SDL}/selftest.img pictures ${PICTURES})
        add_test(NAME verilog-ula-sdl-16
                 COMMAND ${WITH} SDL_VIDEODRIVER=dummy
                         ${B_ULA_SDL}/tb_sdl --scale 1 --mhz 0 --disk 0 --selftest
                         ${BUILD}/ring-16/nuc.hex "${B_ULA_SDL}/selftest.img,${PICTURES}")
        needs(verilog-ula-sdl-16 verilog-ula-sdl-test-16)
        set_tests_properties(verilog-ula-sdl-16 PROPERTIES TIMEOUT 240)
    endif()
endif()

# The memory by itself, against a model of it (rtl/tb_mem.cpp).
cells_of(ADDR ${RTL_MEMORY} 64)
add_custom_command(
        OUTPUT            ${RB}/c64/tb_mem
        COMMAND           ${MKDIR} ${RB}/c64
        COMMAND           ${VERILATED} -CFLAGS "-DW=64 -DAB=${ADDR} -DLAT=1" --cc hf_mem.v
                            --exe ${RTL}/tb_mem.cpp --Mdir ${RB}/c64/mem -o ../tb_mem --build -j 4 > ${RB}/c64/tb_mem.log 2>&1
        WORKING_DIRECTORY ${RTL}
        COMMENT           "The Verilog memory (what Verilator says is in ${RB}/c64/tb_mem.log)"
        DEPENDS           rtl/hf_mem.v rtl/tb_mem.cpp
        VERBATIM)
add_custom_target(verilog-memory DEPENDS ${RB}/c64/tb_mem)
add_test(NAME verilog-memory COMMAND ${RB}/c64/tb_mem)
needs(verilog-memory verilog-memory)

# Synthesis.
set(SYNTH_CELL 64 CACHE STRING "the bits of a cell of the system `synth` synthesises")
set(SYNTH_ADDR "" CACHE STRING "the log2 of the cells of its memory: as much as a CPU is tested with, if it is not said")
set(SYNTH_LAT 1 CACHE STRING "the cycles after it is asked for that what its memory read is back")
option(SYNTH_KROM "its kernel is in a ROM" OFF)
set(SYNTH_AB ${SYNTH_ADDR})
if(NOT SYNTH_AB)
    cells_of(SYNTH_AB ${RTL_MEMORY} ${SYNTH_CELL})
endif()
set(S ${RB}/synth-c${SYNTH_CELL}-ab${SYNTH_AB})
if(NOT SYNTH_LAT EQUAL 1)
    string(APPEND S -lat${SYNTH_LAT})
endif()
default_machine(SYNTH_MACHINE ${SYNTH_CELL})
set(SYNTH_ROM)
set(SYNTH_READ read_verilog)
set(SYNTH_IS 0)
if(SYNTH_KROM)
    string(APPEND S -krom)
    set(SYNTH_ROM COMMAND memimage ${BUILD}/${SYNTH_MACHINE}/nuc.hex ${S} ${SYNTH_AB})
    set(SYNTH_READ read_verilog -DHF_KROM -I${S})
    set(SYNTH_IS 1)
endif()
string(REPLACE ";" " " SYNTH_READ "${SYNTH_READ}")

# nextpnr-ecp5, where it is not here and no package has it, as Homebrew has
# none: nextpnr's source, fetched as it was at the release Homebrew builds
# its nextpnr-ice40 from (0.11.1), and built for the one ECP5 that `synth`
# places for.  It is built when `synth` is first asked for, in
# build/nextpnr/, and that takes a while; what it says is kept there.
#
# The chip's database is made from Project Trellis's, by a Python program
# that has Trellis's own module in it (pytrellis).  That module is built
# for one Python and no other, so the Python is found by asking each that
# is beside Trellis whether it can have it.
set(NEXTPNR_BUILT)
if(NOT NEXTPNR AND TRELLIS AND BOOST_HEADER AND EIGEN_HEADER)
    get_filename_component(TRELLIS_AT ${TRELLIS} DIRECTORY)
    get_filename_component(TRELLIS_AT ${TRELLIS_AT} DIRECTORY)
    file(GLOB PYTHONS ${TRELLIS_AT}/bin/python3.*)
    list(FILTER PYTHONS INCLUDE REGEX "/python3\\.[0-9]+$")
    list(SORT PYTHONS COMPARE NATURAL ORDER DESCENDING)
    set(TRELLIS_PYTHON)
    foreach(PYTHON ${PYTHONS})
        execute_process(COMMAND ${PYTHON} -c "import pytrellis"
                        WORKING_DIRECTORY ${TRELLIS_AT}/lib/trellis
                        RESULT_VARIABLE FAILED OUTPUT_QUIET ERROR_QUIET)
        if(NOT FAILED)
            set(TRELLIS_PYTHON ${PYTHON})
            break()
        endif()
    endforeach()
    if(TRELLIS_PYTHON)
        set(NB ${BUILD}/nextpnr)
        if(POLICY CMP0225)              # nothing of it is installed, and where it would be is left unsaid, as it was
            cmake_policy(SET CMP0225 OLD)
        endif()
        ExternalProject_Add(nextpnr
                GIT_REPOSITORY    https://github.com/YosysHQ/nextpnr
                GIT_TAG           62e659ed6748e9f60b2a4aa25dd4fe79a9605881
                GIT_SUBMODULES    ""
                SOURCE_DIR        ${NB}/source
                BINARY_DIR        ${NB}/made
                CMAKE_ARGS        -DARCH=ecp5 -DECP5_DEVICES=85k -DBUILD_PYTHON=OFF
                                  -DTRELLIS_INSTALL_PREFIX=${TRELLIS_AT} -DCMAKE_PREFIX_PATH=${TRELLIS_AT}
                                  -DPython3_EXECUTABLE=${TRELLIS_PYTHON}
                BUILD_COMMAND     ${CMAKE_COMMAND} --build <BINARY_DIR> --target nextpnr-ecp5 -j 4
                INSTALL_COMMAND   ""
                LOG_DIR           ${NB}
                LOG_CONFIGURE     TRUE
                LOG_BUILD         TRUE
                LOG_OUTPUT_ON_FAILURE TRUE
                EXCLUDE_FROM_ALL  TRUE)
        set(NEXTPNR ${NB}/made/nextpnr-ecp5)
        set(NEXTPNR_BUILT nextpnr)
    else()
        message(WARNING "nextpnr-ecp5 cannot be built here: no Python in ${TRELLIS_AT}/bin has Project Trellis's module, which is in ${TRELLIS_AT}/lib/trellis.")
    endif()
endif()

set(SYNTH_FILES "${SOC_VERILOG}")
string(REPLACE ";" " " SYNTH_FILES "${SYNTH_FILES}")
tool(synth_said rtl/synth.c)
add_custom_target(synth
        COMMAND           ${MKDIR} ${S}
        ${SYNTH_ROM}
        COMMAND           ${YOSYS} -q -l ${S}/yosys.log -p
                            "${SYNTH_READ} ${SYNTH_FILES}; chparam -set W ${SYNTH_CELL} -set AB ${SYNTH_AB} -set LAT ${SYNTH_LAT} soc; synth_ecp5 -top soc -json ${S}/soc.json"
        COMMAND           ${NEXTPNR} --85k --package CABGA381 --json ${S}/soc.json --lpf-allow-unconstrained
                            --timing-allow-fail -q -l ${S}/nextpnr.log || ${CMAKE_COMMAND} -E true
        COMMAND           synth_said ${S}/nextpnr.log
                            "W=${SYNTH_CELL} LAT=${SYNTH_LAT} KROM=${SYNTH_IS} memory 2^${SYNTH_AB} cells:"
                            > ${S}/result.txt
        COMMAND           ${CAT} ${S}/result.txt
        COMMAND           ${KEEP} synth ${RTL}/hexaforth.v ${S}/result.txt ${S}/nextpnr.log
        WORKING_DIRECTORY ${RTL}
        VERBATIM)
add_dependencies(synth machine-${SYNTH_MACHINE} ${NEXTPNR_BUILT})
