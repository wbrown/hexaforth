#
# `gates`: how big the CPU is, beside a Z80 and a 68000.
#
# Each is put through one flow of Yosys, to NAND gates of two inputs,
# inverters and D flip-flops, and what it comes to is given as gates
# (bench/gates.c).  A memory that is a register file is made flip-flops,
# and one that is a ROM or a stack is left a memory and said, not counted.
# The CPU is rtl/hexaforth.v with cells of 16 bits, of 32 and of 64, and
# each again without its multiplier, which the other two have none of.
#
# The other two are not kept here.  They are fetched, as they were when
# this was written: TV80 for the Z80, and fx68k for the 68000, whose
# microcode is the ROMs that are left out.  fx68k's structures are made
# packed for Yosys to read (bench/packed.cmake), which changes nothing they
# are.
#
# It wants yosys.  Everything is kept in build/bench/gates/: BB and BENCH
# are the benchmarks' (cmake/bench.cmake), and RTL the Verilog's.
#
set(GB ${BB}/gates)
if(YOSYS)
    tool(gates_said bench/gates.c)

    # One flow for every CPU: what it is called, where its Verilog is, its
    # top module, what reads it (a line each), the memories to make
    # flip-flops, and whether its multipliers are left out.
    function(gates LABEL)
        cmake_parse_arguments(OF "NO_MULTIPLIER" "IN;TOP;MEMORIES;ULA_PINS" "READ;AFTER" ${ARGN})
        string(REPLACE ";" "\n" READ "${OF_READ}")
        set(MAP "techmap")
        if(OF_NO_MULTIPLIER)
            set(MAP "techmap t:$mul %n")
        endif()
        set(MEMORIES)
        if(OF_MEMORIES)
            set(MEMORIES "memory_map ${OF_MEMORIES}")
        endif()
        file(WRITE ${GB}/${LABEL}.ys
"${READ}
hierarchy -top ${OF_TOP}
proc -norom
synth -top ${OF_TOP} -flatten -noalumacc -run :fine
${MEMORIES}
opt -fast -full
${MAP}
opt -fast
abc -g NAND
opt -fast
dfflegalize -cell $_DFF_P_ 01 -cell $_DFF_PN0_ 01 -cell $_DFF_PN1_ 01 -cell $_DFF_PP0_ 01 -cell $_DFF_PP1_ 01
abc -g NAND
opt_clean
tee -o ${GB}/${LABEL}.stat stat
")
        add_custom_command(
                OUTPUT            ${GB}/${LABEL}.stat
                COMMAND           ${YOSYS} -q -l ${GB}/${LABEL}.log -s ${GB}/${LABEL}.ys > ${GB}/${LABEL}.out 2>&1
                WORKING_DIRECTORY ${OF_IN}
                COMMENT           "Gates: ${LABEL} (what Yosys says is in ${GB}/${LABEL}.log)"
                DEPENDS           ${GB}/${LABEL}.ys ${OF_AFTER})
        set_property(GLOBAL APPEND PROPERTY GATES ${LABEL})
        if(OF_ULA_PINS)
            set_property(GLOBAL PROPERTY GATES_ULA_${LABEL} ${OF_ULA_PINS})
        endif()
    endfunction()

    foreach(CELL 16 32 64)
        set(READ "read_verilog hexaforth.v" "chparam -set W ${CELL} -set LAT 1 hexaforth")
        gates(hexaforth-${CELL} IN ${RTL} TOP hexaforth READ ${READ} AFTER rtl/hexaforth.v)
        gates(hexaforth-${CELL}-no-multiplier IN ${RTL} TOP hexaforth READ ${READ} AFTER rtl/hexaforth.v NO_MULTIPLIER)
    endforeach()

    gates(hf-video-16 IN ${RTL} TOP hf_video
          READ "read_verilog hf_video.v" "chparam -set W 16 hf_video"
          AFTER rtl/hf_video.v)
    gates(hf-ring-host-16 IN ${RTL} TOP hf_ring_host
          READ "read_verilog hf_ring_host.v" "chparam -set W 16 hf_ring_host"
          AFTER rtl/hf_ring_host.v)
    gates(hf-ring-term IN ${RTL} TOP hf_ring_term
          READ "read_verilog hf_ring_tap.v hf_ring_term.v"
          AFTER rtl/hf_ring_tap.v rtl/hf_ring_term.v)
    gates(hf-ring-disk IN ${RTL} TOP hf_ring_disk
          READ "read_verilog hf_ring_tap.v hf_ring_disk.v"
          AFTER rtl/hf_ring_tap.v rtl/hf_ring_disk.v)
    gates(hf-ring-kbd IN ${RTL} TOP hf_ring_kbd
          READ "read_verilog hf_ring_tap.v hf_ring_kbd.v"
          AFTER rtl/hf_ring_tap.v rtl/hf_ring_kbd.v)
    gates(hf-ring-mouse IN ${RTL} TOP hf_ring_mouse
          READ "read_verilog hf_ring_tap.v hf_ring_mouse.v"
          AFTER rtl/hf_ring_tap.v rtl/hf_ring_mouse.v)
    gates(ula-slice4 IN ${RTL} TOP ula_slice4 ULA_PINS 38
          READ "read_verilog ula_slice4.v"
          AFTER rtl/ula_slice4.v)
    gates(ula-ctrl IN ${RTL} TOP ula_ctrl ULA_PINS 38
          READ "read_verilog ula_ctrl.v"
          AFTER rtl/ula_ctrl.v)
    gates(ula-video IN ${RTL} TOP ula_video ULA_PINS 38
          READ "read_verilog ula_video.v"
          AFTER rtl/ula_video.v)
    gates(ula-ring-host IN ${RTL} TOP ula_ring_host ULA_PINS 38
          READ "read_verilog ula_ring_host.v"
          AFTER rtl/ula_ring_host.v)
    gates(ula-ring-tap2 IN ${RTL} TOP ula_ring_tap2
          READ "read_verilog ula_ring_tap2.v"
          AFTER rtl/ula_ring_tap2.v)
    gates(ula-periph IN ${RTL} TOP ula_periph ULA_PINS 38
          READ "read_verilog ula_ring_tap2.v ula_periph.v"
          AFTER rtl/ula_ring_tap2.v rtl/ula_periph.v)
    gates(ula-hf8-ctl IN ${RTL} TOP ula_hf8_ctl ULA_PINS 38
          READ "read_verilog ula_hf8_ctl.v"
          AFTER rtl/ula_hf8_ctl.v)
    gates(ula-hf8-dp IN ${RTL} TOP ula_hf8_dp ULA_PINS 38
          READ "read_verilog ula_hf8_dp.v"
          AFTER rtl/ula_hf8_dp.v)
    gates(ula-ring-io IN ${RTL} TOP ula_ring_io ULA_PINS 38
          READ "read_verilog ula_ring_io.v"
          AFTER rtl/ula_ring_io.v)

    source_fetched(tv80 https://github.com/hutch31/tv80 66a131c38d05ef58b3d8c4f1507a72e6e4aa5d65 ${GB}/tv80)
    gates(z80-tv80 IN ${GB}/tv80/rtl/core TOP tv80s
          READ "read_verilog tv80s.v tv80_core.v tv80_alu.v tv80_mcode.v tv80_reg.v"
          MEMORIES "t:$mem_v2" AFTER tv80)

    source_fetched(fx68k https://github.com/ijor/fx68k 0602ee4627b10f301298f2673d826cdd6baa9327 ${GB}/fx68k)
    set(PACKED ${GB}/fx68k-packed)
    add_custom_command(
            OUTPUT            ${PACKED}/fx68k.sv
            COMMAND           ${MKDIR} ${PACKED}
            COMMAND           ${COPY} ${GB}/fx68k/fx68kAlu.sv ${GB}/fx68k/uaddrPla.sv
                                ${GB}/fx68k/microrom.mem ${GB}/fx68k/nanorom.mem ${PACKED}
            COMMAND           ${CMAKE_COMMAND} -DFROM=${GB}/fx68k/fx68k.sv -DTO=${PACKED}/fx68k.sv -P ${BENCH}/packed.cmake
            DEPENDS           fx68k bench/packed.cmake)
    gates(m68000-fx68k IN ${PACKED} TOP fx68k
          READ "read_verilog -sv fx68k.sv fx68kAlu.sv uaddrPla.sv"
          MEMORIES "fx68k/excUnit.regs68L fx68k/excUnit.regs68H" AFTER ${PACKED}/fx68k.sv)

    get_property(GATES GLOBAL PROPERTY GATES)
    set(COUNTED)
    set(SAID)
    foreach(LABEL ${GATES})
        list(APPEND COUNTED ${GB}/${LABEL}.stat)
        get_property(ULA_MAX GLOBAL PROPERTY GATES_ULA_${LABEL})
        if(ULA_MAX)
            list(APPEND SAID COMMAND gates_said ${LABEL} ${GB}/${LABEL}.stat --ula ${ULA_MAX})
        else()
            list(APPEND SAID COMMAND gates_said ${LABEL} ${GB}/${LABEL}.stat)
        endif()
    endforeach()
    add_custom_target(gates ${SAID} COMMAND ${KEEP} gates ${RTL}/hexaforth.v ${COUNTED} DEPENDS ${COUNTED})

    tool(board_svg util/board_svg.c)
    set(ULA_STATS ${GB}/ula-slice4.stat ${GB}/ula-ctrl.stat
                  ${GB}/ula-video.stat ${GB}/ula-ring-host.stat
                  ${GB}/ula-hf8-ctl.stat ${GB}/ula-hf8-dp.stat
                  ${GB}/ula-ring-io.stat)
    add_custom_target(board
            COMMAND           board_svg ${CMAKE_SOURCE_DIR}/doc/ula-board.svg ${ULA_STATS}
            WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
            DEPENDS           board_svg ${ULA_STATS}
            VERBATIM)
else()
    add_custom_target(gates COMMAND ${ECHO} "gates: not run: there is no yosys")
endif()
