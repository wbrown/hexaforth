#
# The benchmarks: what the machine costs to do its work, in clocks.
#
# Runtime is clocks, and the Verilog CPU is what has them (rtl/tb.cpp), so
# the work is done there: on each machine of util/machines, with as much
# memory as it has, and with what the memory read back a cycle after it is
# asked for and two (LAT).  A piece of work is a file that is typed at the
# nucleus's prompt, the same file on every machine:
#
#   bench-draw      bench/draw.fs: text, fills and scrolls.  What it leaves
#                   on the display is compared with what the reference VM
#                   leaves there when the same is typed at it
#   bench-dither    bench/dither.fs: the Mandrill read from a disk a block
#                   at a time, as the system reads it, and dithered, from
#                   its three samples and from its grays, at its own size
#                   and at half of it, and from its half-size grays at their
#                   own size and at twice it.  Each bitmap is compared with the
#                   dither a pixel at a time (test/dither.c).  A machine
#                   that has not the memory for one says so, and that is
#                   what is printed
#   bench-gray      bench/gray.fs: keeping the Mandrill as gray in sixteen
#                   levels, one sample per 4 by 4 pixels (forth/gray.fs);
#                   loading the blue noise mask from the disk; drawing the
#                   whole picture through it at half size; and copying the
#                   bitmap to the display (copy-bits): a figure for each.
#                   The bitmap, and the display where it was copied, are
#                   compared with the same done a pixel at a time
#                   (test/gray.h)
#   bench-view      bench/view.fs: the Mandrill made as the picture viewer
#                   makes it (forth/view.fs), on the whole system: a block
#                   read from one disk, its rows dithered, and each block
#                   of the bitmap written to the machine's first disk, at
#                   the picture's own size and at half of it.  The bitmap
#                   is read from that disk and compared with the same
#                   dither.  One block of the bitmap is in memory at a
#                   time, so the machine of 64K cells makes the picture at
#                   its own size with the whole desktop's system
#   bench-io        bench/io.fs: reading the Mandrill and its grays from
#                   disk through forth/tiff.fs without dithering, and
#                   writing the blocks of a full-size bitmap to the
#                   machine's first disk.  bench_check verifies the last
#                   row read of each picture and the blocks written to the
#                   disk
#
# and two things are there to compare the machine with:
#
#   bench-m68k      the same dither and the same drawing (bench/draw.fs) on
#                   a 68000 (bench/m68k/).  The dither starts with the
#                   picture already in memory and is compared a pixel at a
#                   time.  The drawing runs through Macintosh QuickDraw and
#                   is compared a pixel at a time with the 16-bit reference
#                   VM's display.  It wants m68k-elf-as and fetches Musashi
#                   and QuickDraw
#   gates           how big the CPU is beside a Z80 and a 68000
#
#   bench           bench-draw, bench-dither, bench-gray, bench-view,
#                   bench-io and bench-m68k
#
# One is counted on the reference VM, in instructions:
#
#   playing-64      a fixed game of Shufflepuck Cantina (bench/shufflepuck.fs)
#                   on the machine that boots from a disk: what opening it,
#                   drawing its table and 400 frames take, with the pointer
#                   moving and with it still.  The same target is there for
#                   each other machine
#
# The dithers that a machine makes on its system with the picture alone are
# tests as well (picture-NAME-PIC-SIZE): the same work typed at the
# reference VM, which the targets `quick` and `check` run.
#
# A figure is printed by what checked the work it is of (bench/check.c),
# and nothing is printed for work that was not checked.  Everything is
# kept in build/bench/; a line a result is printed, and the target fails
# if a check did.  No figure is kept in the repository: what a change costs
# is what this prints before it and after.
#
set(BB ${BUILD}/bench)
set(BENCH ${CMAKE_SOURCE_DIR}/bench)

# The benchmarks' disks, each at most the size of a floppy: the system's, which
# the machine has as its first; the pictures' disk, which has the Mandrill;
# and a disk of the Mandrill's grays and its grays at half size, as
# one-sample TIFFs (GRAYS and SMALL, which are made with the pictures:
# cmake/disks.cmake).  A machine is given the three, and bench/pictures.fs,
# typed at it, finds each picture by its label.  It says a label with
# parse-name, which the nucleus has: the system with the picture alone has
# no s" (macros.fs).
add_custom_command(
        OUTPUT            ${BB}/system.img
        COMMAND           ${MKDIR} ${BB}
        COMMAND           mkdisk ${BB}/system.img > ${BB}/system-disk.log 2>&1
        DEPENDS           mkdisk)
add_custom_command(
        OUTPUT            ${BB}/grays.img
        COMMAND           ${MKDIR} ${BB}
        COMMAND           mkdisk --disk ${BB}/grays.img grays.tiff=${GRAYS} small.tiff=${SMALL}
                            > ${BB}/grays-disk.log 2>&1
        DEPENDS           mkdisk ${GRAYS} ${SMALL})
set(BENCH_DISK_FILES ${BB}/system.img ${PICTURES} ${BB}/grays.img)
set(BENCH_DISKS "${BB}/system.img,${PICTURES},${BB}/grays.img")    # as a machine is told its disks
add_custom_target(bench-disks DEPENDS ${BENCH_DISK_FILES})
add_dependencies(bench-disks pictures picture)

# How often each cell of the dithered picture occurs, cut into cells of 16,
# 32 and 64 pixels (bench/patterns.c): the target cell-patterns prints it
# for the picture at its own size and at half, and keeps it in
# build/bench/patterns-own.txt and patterns-half.txt.
tool(patterns bench/patterns.c bench/tiff.c test/dither.c)
add_custom_target(cell-patterns
        COMMAND           ${MKDIR} ${BB}
        COMMAND           patterns ${PICTURE} own > ${BB}/patterns-own.txt
        COMMAND           patterns ${PICTURE} half > ${BB}/patterns-half.txt
        COMMAND           ${CAT} ${BB}/patterns-own.txt ${BB}/patterns-half.txt
        DEPENDS           picture ${PICTURE})

# Three ways a picture could be stored are tried on the Mandrill, Peppers
# and the F-16, each by a tool of bench/ named as its target is: the target
# NAME-report prints what the tool says of each picture, at each size where
# it takes one, and each is left as pictures in build/bench/NAME/, in a
# directory named for the picture and the size.
#
#   tiles-report    as a codebook of tiles and a tile's number for each
#                   place, drawn as a font is (bench/tiles.c): how small,
#                   and how near the dither, at its own size and at half
#   masks-report    kept as gray, in few bits and at less than its size,
#                   and drawn black and white through a threshold mask
#                   (bench/masks.c): how small, at the same two sizes
#   quads-report    one byte per 2 by 2 block, expanded back to full size
#                   and dithered (bench/quads.c): each way's size, and how
#                   far it is from the picture's grays
function(pictures_report NAME)                          # and the sizes its tool takes, if it takes one
    tool(${NAME} bench/${NAME}.c bench/tiff.c test/dither.c)
    set(EACH ${ARGN})
    if(NOT EACH)
        set(EACH whole)
    endif()
    set(SAID)
    foreach(SOURCE ${PICTURE} ${PEPPERS} ${AIRPLANE})
        get_filename_component(PIC ${SOURCE} NAME_WE)
        foreach(SIZE ${EACH})
            set(AT ${BB}/${NAME}/${PIC})
            set(OF)
            if(ARGN)
                set(AT ${AT}-${SIZE})
                set(OF ${SIZE})
            endif()
            add_custom_command(
                    OUTPUT            ${AT}.txt
                    COMMAND           ${MKDIR} ${AT}
                    COMMAND           ${NAME} ${SOURCE} ${OF} ${AT} > ${AT}.txt
                    DEPENDS           ${NAME} ${SOURCE})
            list(APPEND SAID ${AT}.txt)
        endforeach()
    endforeach()
    add_custom_target(${NAME}-report
            COMMAND           ${CAT} ${SAID}
            DEPENDS           ${SAID})
endfunction()
pictures_report(tiles own half)
pictures_report(masks own half)
pictures_report(quads)

# The dithers that are timed, each as PICTURE:SIZE:CHECKED.  PICTURE is
# one of the pictures in blocks.fs, SIZE is the size it is dithered at, and
# CHECKED is which dither of the Mandrill the bitmap must match.  The small
# grays are the Mandrill at half size: dithered at their own size they
# match the Mandrill dithered at half, and dithered at twice their size,
# with each gray as a 2 by 2, they match "doubled" (see bench/check.c).
# asks-PIC-SIZE.fs is what is typed after bench/dither.fs to run one: it
# dithers, prints where the bitmap is, and stops.  dither-costs counts the
# Mandrill and its grays at half size (COSTED_PICTURES).
set(COSTED_PICTURES gray colour)
set(DITHERS gray:own:own gray:half:half colour:own:own colour:half:half small:own:half small:twice:doubled)
foreach(DITHER ${DITHERS})
    string(REPLACE ":" ";" DITHER ${DITHER})
    list(GET DITHER 0 PIC)
    list(GET DITHER 1 SIZE)
    file(WRITE ${BB}/asks-${PIC}-${SIZE}.fs "mark ${PIC}-picture ${SIZE} mark\nb @ . b 1+ @ .\nbye\n")
endforeach()

# What is typed after bench/gray.fs: keep the colour picture as gray, one
# sample per 1 << GRAY_KEEP pixels a side; load the GRAY_MASK by GRAY_MASK
# blue noise mask; draw the whole picture through it, each sample 1 <<
# GRAY_DRAW pixels a side; copy the bitmap to the display at GRAY_AT pixels
# across at the top, as a window shows it (its content is a pixel in from
# the frame, so rarely on a cell boundary); print where the bitmap is; and
# stop.  This is the viewer's work on the 16-bit machine, which lacks the
# memory to draw the gray at full size.  check is given the same numbers.
set(GRAY_KEEP 2)
set(GRAY_DRAW 1)
set(GRAY_MASK 64)
set(GRAY_AT 1)
file(WRITE ${BB}/asks-gray.fs
     "display-init\n"
     "mark colour-picture ${GRAY_KEEP} keep mark 0 mask-blue${GRAY_MASK} m ! mark ${GRAY_DRAW} draw mark "
     "${GRAY_DRAW} ${GRAY_AT} show mark\n"
     "b @ . b 1+ @ .\nbye\n")

# The pictures the viewer makes that are timed, each as PICTURE:SIZE.  The
# viewer is given a window with room for the picture at its own size, or
# at half of it, which are the two the desktop opens (forth/view.fs).
# asks-view-PIC-SIZE.fs is what is typed after bench/view.fs to run one: it
# finds the window's size, has the viewer make the picture, and stops.
set(VIEWS colour:own colour:half)
foreach(VIEW ${VIEWS})
    string(REPLACE ":" ";" VIEW ${VIEW})
    list(GET VIEW 0 PIC)
    list(GET VIEW 1 SIZE)
    file(WRITE ${BB}/asks-view-${PIC}-${SIZE}.fs "${PIC}-picture ${SIZE} mark view mark\nbye\n")
endforeach()

# A benchmark's work, counted: bench/WORK.fs and what is typed after it
# (ASKS), typed at the counting VM of the machine NAME, with the benchmarks'
# disks.  What was typed, what the machine printed and the work by place
# are left in the directory K: typed.fs, typed.out and work.
function(work_counted K NAME WORK ASKS)
    set(NUC ${BUILD}/${NAME}/nuc.hex)
    add_custom_command(
            OUTPUT            ${K}/work
            COMMAND           ${MKDIR} ${K}
            COMMAND           ${CAT} ${BENCH}/pictures.fs ${BENCH}/${WORK}.fs ${ASKS} > ${K}/typed.fs
            COMMAND           ${WITH} RUN_WORK=${K}/work
                                $<TARGET_FILE:counting> ${NUC} ${BENCH_DISKS} < ${K}/typed.fs > ${K}/typed.out 2>&1
            DEPENDS           counting machine-${NAME} ${NUC} ${BENCH_DISK_FILES} bench/pictures.fs
                              bench/${WORK}.fs picture ${PICTURE}
            VERBATIM)
endfunction()

# The system a machine dithers on.  The machine of 64K cells, with the
# whole desktop, lacks the memory for a bitmap of the Mandrill's size, so
# it dithers one on its system with the picture alone (forth/picture.fs).
# dither_system sets SYSTEM_IMAGE to the image of the system that the
# machine NAME, whose addresses are ADDR bits, makes the dither MADE on.
# Where that is the system with the picture alone, it sets ALONE to the
# target that makes that system.
function(dither_system NAME ADDR MADE)
    set(SYSTEM_IMAGE ${BUILD}/${NAME}/nuc.hex PARENT_SCOPE)
    set(ALONE "" PARENT_SCOPE)
    if(NOT MADE STREQUAL "half" AND ADDR EQUAL 16)
        set(SYSTEM_IMAGE ${BUILD}/${NAME}/picture/nuc.hex PARENT_SCOPE)
        set(ALONE picture-system-${NAME} PARENT_SCOPE)
    endif()
endfunction()

# The work on a machine: its nucleus, the reference VM, the Verilog CPU
# with as much memory (verilog_cpu, cmake/verilog.cmake), and what checks a
# bitmap of its kind (bench_check).  picture_test types a dither's files at
# the reference VM and checks the bitmap as bench_check does
# (bench/bitmaps.h).
machine_tool(bench_check bench/check.c bench/tiff.c test/dither.c)
machine_tool(picture_test test/picture_test.c test/dither.c bench/tiff.c ${TYPED_SOURCES})
function(bench_on NAME)
    string(REGEX MATCH "CELL_BITS=([0-9]+)" HAS "${SIZES_OF_${NAME}}")
    set(CELL ${CMAKE_MATCH_1})
    string(REGEX MATCH "ADDR_BITS=([0-9]+)" HAS "${SIZES_OF_${NAME}}")
    set(ADDR ${CMAKE_MATCH_1})
    set(NUC ${BUILD}/${NAME}/nuc.hex)
    foreach(LAT 1 2)
        set(T ${BB}/tb-${NAME}-${LAT})
        verilog_cpu(${T} ${CELL} ${ADDR} ${LAT})
        set_property(GLOBAL APPEND PROPERTY BENCH_PARTS ${T}/tb)
        set(ON "${CELL} bits LAT=${LAT}")
        set(WANTS bench-parts ${T}/tb ${BENCH_DISK_FILES} machine-${NAME} ${NUC} bench_check)

        set(J ${BB}/draw-${NAME}-${LAT})
        add_custom_command(
                OUTPUT            ${J}.txt
                COMMAND           ${T}/tb run ${NUC} ${BENCH_DISKS} ${J}.mem < ${BENCH}/draw.fs > ${J}.out 2> ${J}.err
                COMMAND           hexaforth ${NUC} ${BENCH_DISKS} ${J}.vm < ${BENCH}/draw.fs > ${J}.vm.out 2>&1
                COMMAND           bench_check ${NUC} display ${J}.vm ${J}.mem ${J}.err draw "${ON}" text fills scrolls
                                    > ${J}.txt 2> ${J}.check
                COMMAND           ${REMOVE} ${J}.mem ${J}.vm
                DEPENDS           ${WANTS} hexaforth bench/draw.fs
                VERBATIM)
        set_property(GLOBAL APPEND PROPERTY DRAW_FIGURES ${J}.txt)
        set_property(GLOBAL APPEND PROPERTY DRAW_KEPT
                     COMMAND ${KEEP} draw-${NAME}-${LAT} ${NUC} ${J}.txt ${BENCH}/draw.fs)

        foreach(DITHER ${DITHERS})
            string(REPLACE ":" ";" DITHER ${DITHER})
            list(GET DITHER 0 PIC)
            list(GET DITHER 1 SIZE)
            list(GET DITHER 2 MADE)
            set(J ${BB}/dither-${PIC}-${SIZE}-${NAME}-${LAT})
            # A dither made on the system with the picture alone says so in
            # its line.
            dither_system(${NAME} ${ADDR} ${MADE})
            set(SAYS "${ON}")
            set(SYSTEM_WANTS)
            if(ALONE)
                set(SAYS "${ON}, picture.fs")
                set(SYSTEM_WANTS ${ALONE} ${SYSTEM_IMAGE})
            endif()
            add_custom_command(
                    OUTPUT            ${J}.txt
                    COMMAND           ${CAT} ${BENCH}/tb-disk.fs ${BENCH}/pictures.fs ${BENCH}/dither.fs
                                        ${BB}/asks-${PIC}-${SIZE}.fs > ${J}.fs
                    COMMAND           ${T}/tb run ${SYSTEM_IMAGE} ${BENCH_DISKS} ${J}.mem < ${J}.fs > ${J}.out 2> ${J}.err
                    COMMAND           bench_check ${SYSTEM_IMAGE} picture ${PICTURE} ${MADE} ${J}.mem ${J}.out ${J}.err
                                        "dither ${PIC} ${SIZE}" "${SAYS}" > ${J}.txt 2> ${J}.check
                    COMMAND           ${REMOVE} ${J}.mem
                    DEPENDS           ${WANTS} ${SYSTEM_WANTS} bench/pictures.fs bench/tb-disk.fs bench/dither.fs
                                        picture ${PICTURE}
                    VERBATIM)
            set_property(GLOBAL APPEND PROPERTY DITHER_FIGURES ${J}.txt)
            set_property(GLOBAL APPEND PROPERTY DITHER_KEPT
                         COMMAND ${KEEP} dither-${PIC}-${SIZE}-${NAME}-${LAT} ${SYSTEM_IMAGE} ${J}.txt ${J}.fs)
        endforeach()

        set(J ${BB}/gray-${NAME}-${LAT})
        add_custom_command(
                OUTPUT            ${J}.txt
                COMMAND           ${CAT} ${BENCH}/tb-disk.fs ${BENCH}/pictures.fs ${BENCH}/gray.fs
                                    ${BB}/asks-gray.fs > ${J}.fs
                COMMAND           ${T}/tb run ${NUC} ${BENCH_DISKS} ${J}.mem < ${J}.fs > ${J}.out 2> ${J}.err
                COMMAND           bench_check ${NUC} gray ${PICTURE} ${GRAY_KEEP} ${GRAY_DRAW} ${GRAY_MASK} ${GRAY_AT}
                                    ${J}.mem ${J}.out ${J}.err "gray colour" "${ON}" keep mask draw copy
                                    > ${J}.txt 2> ${J}.check
                COMMAND           ${REMOVE} ${J}.mem
                DEPENDS           ${WANTS} bench/pictures.fs bench/tb-disk.fs bench/gray.fs picture ${PICTURE}
                VERBATIM)
        set_property(GLOBAL APPEND PROPERTY GRAY_FIGURES ${J}.txt)
        set_property(GLOBAL APPEND PROPERTY GRAY_KEPT
                     COMMAND ${KEEP} gray-${NAME}-${LAT} ${NUC} ${J}.txt ${J}.fs)

        # The viewer writes its bitmap to the machine's first disk, so each
        # run's first disk is a copy of the system's, which the test bench
        # writes back and bench_check then reads.
        foreach(VIEW ${VIEWS})
            string(REPLACE ":" ";" VIEW ${VIEW})
            list(GET VIEW 0 PIC)
            list(GET VIEW 1 SIZE)
            set(J ${BB}/view-${PIC}-${SIZE}-${NAME}-${LAT})
            add_custom_command(
                    OUTPUT            ${J}.txt
                    COMMAND           ${CAT} ${BENCH}/tb-disk.fs ${BENCH}/pictures.fs ${BENCH}/view.fs
                                        ${BB}/asks-view-${PIC}-${SIZE}.fs > ${J}.fs
                    COMMAND           ${COPY} ${BB}/system.img ${J}.img
                    COMMAND           ${T}/tb run ${NUC} "${J}.img,${PICTURES},${BB}/grays.img"
                                        < ${J}.fs > ${J}.out 2> ${J}.err
                    COMMAND           bench_check ${NUC} view ${PICTURE} ${SIZE} ${J}.img ${J}.out ${J}.err
                                        "view ${PIC} ${SIZE}" "${ON}" > ${J}.txt 2> ${J}.check
                    COMMAND           ${REMOVE} ${J}.img
                    DEPENDS           ${WANTS} bench/pictures.fs bench/tb-disk.fs bench/view.fs picture ${PICTURE}
                    VERBATIM)
            set_property(GLOBAL APPEND PROPERTY VIEW_FIGURES ${J}.txt)
            set_property(GLOBAL APPEND PROPERTY VIEW_KEPT
                         COMMAND ${KEEP} view-${PIC}-${SIZE}-${NAME}-${LAT} ${NUC} ${J}.txt ${J}.fs)
        endforeach()

        set(J ${BB}/io-${NAME}-${LAT})
        add_custom_command(
                OUTPUT            ${J}.txt
                COMMAND           ${CAT} ${BENCH}/tb-disk.fs ${BENCH}/pictures.fs ${BENCH}/io.fs > ${J}.fs
                COMMAND           ${COPY} ${BB}/system.img ${J}.img
                COMMAND           ${T}/tb run ${NUC} "${J}.img,${PICTURES},${BB}/grays.img" ${J}.mem
                                    < ${J}.fs > ${J}.out 2> ${J}.err
                COMMAND           bench_check ${NUC} io ${PICTURE} ${J}.mem ${J}.img ${J}.out ${J}.err
                                    "io" "${ON}" "colour read" "gray read" "bitmap write"
                                    > ${J}.txt 2> ${J}.check
                COMMAND           ${REMOVE} ${J}.mem ${J}.img
                DEPENDS           ${WANTS} bench/pictures.fs bench/tb-disk.fs bench/io.fs picture ${PICTURE}
                VERBATIM)
        set_property(GLOBAL APPEND PROPERTY IO_FIGURES ${J}.txt)
        set_property(GLOBAL APPEND PROPERTY IO_KEPT
                     COMMAND ${KEEP} io-${NAME}-${LAT} ${NUC} ${J}.txt ${J}.fs)
    endforeach()

    # Each dither made on the system with the picture alone is a test as
    # well (picture-NAME-PIC-SIZE, test/picture_test.c).  The dither takes
    # nearly all the memory that system leaves, and fails when data added
    # to the system leaves less.  The test types the benchmark's files at
    # the reference VM, with the same system and disks, so that the tests
    # run that work as well as the benchmark.
    foreach(DITHER ${DITHERS})
        string(REPLACE ":" ";" DITHER ${DITHER})
        list(GET DITHER 0 PIC)
        list(GET DITHER 1 SIZE)
        list(GET DITHER 2 MADE)
        dither_system(${NAME} ${ADDR} ${MADE})
        if(ALONE)
            set(TEST picture-${NAME}-${PIC}-${SIZE})
            add_test(NAME ${TEST}
                     COMMAND picture_test ${SYSTEM_IMAGE} ${BENCH_DISKS} ${PICTURE} ${MADE}
                             ${BENCH}/pictures.fs ${BENCH}/dither.fs ${BB}/asks-${PIC}-${SIZE}.fs
                     WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
            needs(${TEST} picture_test ${ALONE} bench-disks)
            on_the_vm(${TEST})
        endif()
    endforeach()

    # Where the dither's clocks go (dither-costs-NAME): the same work, at
    # half the picture's size, typed at the machine's counting VM with the
    # VM's own disk, and then what each word costs with all it calls, its
    # loops and its variables (bench/costs.c, in clocks by bench/cycles.h).
    # What is kept is in build/bench/costs-NAME-PIC/, what the machine
    # printed in typed.out there.
    #
    # shorter-dither-NAME is a separate target because its searches are
    # slow.  For each loop that ran in the same work, it searches for the
    # fewest instructions that do one turn (bench/shorter.c).  It writes
    # each result to shorter.txt there as it finds it, and the loop it is
    # searching to shorter.log.
    set(WORKS)
    set(COSTED)
    set(SEARCHED)
    foreach(PIC ${COSTED_PICTURES})
        set(K ${BB}/costs-${NAME}-${PIC})
        work_counted(${K} ${NAME} dither ${BB}/asks-${PIC}-half.fs)
        list(APPEND WORKS ${K}/work)
        list(APPEND COSTED COMMAND ${ECHO} "dither ${PIC} half, cells of ${CELL} bits:"
                           COMMAND costs ${NUC} ${BUILD}/${NAME}/nuc.tables ${BUILD}/${NAME}/nuc.sizes ${K}/work ${K}
                           COMMAND ${KEEP} dither-costs-${PIC} ${NUC} ${K}/work ${K}/typed.fs ${K}/paths.txt
                                     ${K}/loops.txt ${K}/vars.txt)
        list(APPEND SEARCHED COMMAND shorter ${NUC} ${BUILD}/${NAME}/nuc.tables ${K}/work ${K}/shorter.txt
                                       2> ${K}/shorter.log
                             COMMAND ${KEEP} shorter-dither-${PIC} ${NUC} ${K}/shorter.txt)
    endforeach()
    add_custom_target(dither-costs-${NAME} ${COSTED} DEPENDS ${WORKS} WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
    add_custom_target(shorter-dither-${NAME} ${SEARCHED} DEPENDS ${WORKS} WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

    # The same for the gray (gray-costs-NAME): bench/gray.fs's work typed at
    # the counting VM, then the cost of each word, loop and variable, in
    # build/bench/gray-costs-NAME/.
    set(K ${BB}/gray-costs-${NAME})
    work_counted(${K} ${NAME} gray ${BB}/asks-gray.fs)
    add_custom_target(gray-costs-${NAME}
            COMMAND           ${ECHO} "the gray, cells of ${CELL} bits:"
            COMMAND           costs ${NUC} ${BUILD}/${NAME}/nuc.tables ${BUILD}/${NAME}/nuc.sizes ${K}/work ${K}
            COMMAND           ${KEEP} gray-costs ${NUC} ${K}/work ${K}/typed.fs ${K}/paths.txt ${K}/loops.txt ${K}/vars.txt
            DEPENDS           ${K}/work
            WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

    # What a game costs (playing-NAME): the game's source typed at the
    # machine that boots from a disk, and then a fixed game of it
    # (bench/shufflepuck.fs), on the counting VM.  In build/bench/playing-NAME/
    # are what the machine printed (typed.out), its memory, and each word the
    # game's source defines, with how often every instruction of it ran
    # (words.txt).
    set(K ${BB}/playing-${NAME})
    set(AT ${BUILD}/${NAME}/boot)
    report(playing-${NAME}
            COMMAND           ${MKDIR} ${K}
            COMMAND           ${COPY} ${AT}/desk.img ${K}/desk.img
            COMMAND           ${CAT} ${BB}/needs-desk ${GAMES_SOURCES} ${BENCH}/shufflepuck.fs > ${K}/typed.fs
            COMMAND           ${WITH} RUN_WORK=${K}/work
                                $<TARGET_FILE:counting> ${AT}/nuc.hex ${K}/desk.img ${K}/memory
                                < ${K}/typed.fs > ${K}/typed.out 2>&1
            COMMAND           disasm_hex ${AT}/nuc.hex --no-color --memory ${K}/memory --counts ${K}/work > ${K}/words.txt
            COMMAND           ${CAT} ${K}/typed.out
            COMMAND           ${KEEP} playing ${AT}/nuc.hex ${K}/typed.out ${K}/typed.fs ${K}/work ${K}/words.txt
            VERBATIM)
endfunction()
file(WRITE ${BB}/needs-desk "find-disks require desk.fs\n")
foreach(NAME ${MACHINES})
    if("${SIZES_OF_${NAME}}" MATCHES "DISP_W=512" AND "${SIZES_OF_${NAME}}" MATCHES "DISP_H=342")
        set(MAC_DRAW_MACHINE ${NAME})
    endif()
    bench_on(${NAME})
endforeach()
get_property(BENCH_PARTS GLOBAL PROPERTY BENCH_PARTS)
add_custom_target(bench-parts DEPENDS ${BENCH_DISK_FILES} ${BENCH_PARTS})
add_dependencies(bench-parts bench-disks)

# The 68000.  Musashi and QuickDraw are fetched at fixed commits.  lisa
# translates QuickDraw's Lisa Workshop assembly for m68k-elf-as.
tool(lisa bench/m68k/lisa.c)
set(MB ${BB}/m68k)
set(M68K_AT 0x1000)
set(M68K_FIGURES)
if(M68K_AS)
    set(MUSASHI ${BB}/Musashi)
    set(QUICKDRAW ${BB}/QuickDraw)
    source_fetched(musashi https://github.com/kstenerud/Musashi 313ebf1bd9f4d0d93341eb5ce21fd8a119e9dbdd ${MUSASHI})
    source_fetched(quickdraw https://github.com/jrk/QuickDraw 6377ec5d89735a11b3f6e1ae728f555936c7583f ${QUICKDRAW})
    set_source_files_properties(${MUSASHI}/m68kmake.c ${MUSASHI}/m68kcpu.c ${MUSASHI}/softfloat/softfloat.c
                                PROPERTIES GENERATED TRUE)
    tool(m68kmake ${MUSASHI}/m68kmake.c)
    add_dependencies(m68kmake musashi)
    add_custom_command(
            OUTPUT            ${MB}/m68kops.c ${MB}/m68kops.h
            COMMAND           ${MKDIR} ${MB}
            COMMAND           m68kmake ${MB} ${MUSASHI}/m68k_in.c > ${MB}/m68kmake.log 2>&1
            DEPENDS           m68kmake)
    machine_tool(run68k bench/m68k/run68k.c bench/tiff.c test/dither.c
                        ${MUSASHI}/m68kcpu.c ${MB}/m68kops.c ${MUSASHI}/softfloat/softfloat.c)
    target_include_directories(run68k PRIVATE ${MUSASHI} ${MB})
    add_dependencies(run68k musashi)
    left_out(m68kmake run68k)                           # they are made of what is fetched

    set(M68K_ASSEMBLED ${M68K_AS} -m68000 --register-prefix-optional)
    if(MAC_DRAW_MACHINE)
        set(QD_NUC ${BUILD}/${MAC_DRAW_MACHINE}/nuc.hex)
        set(QD_NAMES GrafTypes GrafAsm Lines Rects RRects Ovals Arcs Polygons Regions Bitmaps Pictures
                     Text DrawText DrawLine DrawArc BitBlt RgnBlt Stretch SeekRgn RgnOp PutRgn PutOval
                     PutLine PackRgn SortPoints Angles Util LCursor QuickGlue)
        set(QD_SOURCES)
        foreach(QD_NAME ${QD_NAMES})
            list(APPEND QD_SOURCES ${QUICKDRAW}/${QD_NAME}.a)
        endforeach()
        add_custom_command(
                OUTPUT            ${MB}/quickdraw.s ${MB}/quickdraw.o
                COMMAND           ${MKDIR} ${MB}
                COMMAND           lisa ${MB}/quickdraw.s ${QD_SOURCES}
                COMMAND           ${M68K_ASSEMBLED} -o ${MB}/quickdraw.o ${MB}/quickdraw.s
                DEPENDS           lisa quickdraw)
        add_custom_command(
                OUTPUT            ${MB}/qd.bin
                COMMAND           ${M68K_ASSEMBLED} -o ${MB}/qdglue.o ${BENCH}/m68k/qdglue.s
                COMMAND           ${M68K_LD} -Ttext=${M68K_AT} -e _start -o ${MB}/qd.elf ${MB}/qdglue.o ${MB}/quickdraw.o
                COMMAND           ${M68K_OBJCOPY} -O binary ${MB}/qd.elf ${MB}/qd.bin
                DEPENDS           bench/m68k/qdglue.s ${MB}/quickdraw.o)
        file(WRITE ${MB}/only-text.fs ": pat-rect 2drop 2drop ; : scroll-rect 2drop 2drop 2drop ;\n")
        file(WRITE ${MB}/only-fills.fs ": scroll-rect 2drop 2drop 2drop ;\n")
        add_custom_command(
                OUTPUT            ${MB}/draw-text-vm.mem ${MB}/draw-fills-vm.mem ${MB}/draw-vm.mem
                COMMAND           ${MKDIR} ${MB}
                COMMAND           ${CAT} ${MB}/only-text.fs ${BENCH}/draw.fs > ${MB}/draw-text.fs
                COMMAND           ${CAT} ${MB}/only-fills.fs ${BENCH}/draw.fs > ${MB}/draw-fills.fs
                COMMAND           hexaforth ${QD_NUC} ${BENCH_DISKS} ${MB}/draw-text-vm.mem
                                    < ${MB}/draw-text.fs > ${MB}/draw-text-vm.out 2>&1
                COMMAND           hexaforth ${QD_NUC} ${BENCH_DISKS} ${MB}/draw-fills-vm.mem
                                    < ${MB}/draw-fills.fs > ${MB}/draw-fills-vm.out 2>&1
                COMMAND           hexaforth ${QD_NUC} ${BENCH_DISKS} ${MB}/draw-vm.mem
                                    < ${BENCH}/draw.fs > ${MB}/draw-vm.out 2>&1
                DEPENDS           hexaforth machine-${MAC_DRAW_MACHINE} ${QD_NUC} bench-disks ${BENCH_DISK_FILES}
                                    bench/draw.fs
                VERBATIM)
        foreach(TXMODE copy or)
            set(J ${MB}/draw-${TXMODE})
            add_custom_command(
                    OUTPUT            ${J}.txt
                    COMMAND           run68k ${QD_NUC} draw ${MB}/qd.bin ${M68K_AT}
                                        ${CMAKE_SOURCE_DIR}/forth/mono.fs
                                        ${MB}/draw-text-vm.mem ${MB}/draw-fills-vm.mem ${MB}/draw-vm.mem ${TXMODE}
                                        > ${J}.txt 2> ${J}.log
                    DEPENDS           run68k ${QD_NUC} ${MB}/qd.bin ${MB}/draw-text-vm.mem
                                        ${MB}/draw-fills-vm.mem ${MB}/draw-vm.mem forth/mono.fs)
            list(APPEND M68K_FIGURES ${J}.txt)
        endforeach()
    endif()

    foreach(PART atk gray)
        add_custom_command(
                OUTPUT            ${MB}/${PART}.o
                COMMAND           ${MKDIR} ${MB}
                COMMAND           ${M68K_ASSEMBLED} -o ${MB}/${PART}.o ${BENCH}/m68k/${PART}.s
                DEPENDS           bench/m68k/${PART}.s)
    endforeach()
    # What the 68000 dithers: the Mandrill and its grays, each at its own
    # size and at half.
    foreach(PIC gray colour)
        foreach(SIZE own half)
            set(J ${MB}/${PIC}-${SIZE})
            set(SAMPLES 3)
            if(PIC STREQUAL gray)
                set(SAMPLES 1)
            endif()
            set(HALF 0)
            if(SIZE STREQUAL half)
                set(HALF 1)
            endif()
            add_custom_command(
                    OUTPUT            ${J}.txt
                    COMMAND           ${M68K_ASSEMBLED} --defsym SAMPLES=${SAMPLES} --defsym HALF=${HALF}
                                        -o ${J}.o ${BENCH}/m68k/glue.s
                    COMMAND           ${M68K_LD} -Ttext=${M68K_AT} -e _start -o ${J}.elf ${J}.o ${MB}/atk.o ${MB}/gray.o
                    COMMAND           ${M68K_OBJCOPY} -O binary ${J}.elf ${J}.bin
                    COMMAND           run68k ${J}.bin ${M68K_AT} ${PICTURE} ${PIC} ${SIZE} > ${J}.txt 2> ${J}.log
                    DEPENDS           run68k bench/m68k/glue.s ${MB}/atk.o ${MB}/gray.o picture ${PICTURE})
            list(APPEND M68K_FIGURES ${J}.txt)
        endforeach()
    endforeach()
else()
    file(WRITE ${BB}/m68k.txt "m68k                   68000             not run: there is no m68k-elf-as\n")
    list(APPEND M68K_FIGURES ${BB}/m68k.txt)
endif()

# What was found, as figures: each kind is one target's to make, and the
# targets that print are of those.  A target that prints figures keeps
# them, each under the image it is of (KEEP): every time, since a figure
# that is already kept is not kept again.  The 68000's are of no image of
# this machine's, and change only when its program does.
foreach(KIND DRAW DITHER GRAY VIEW IO)
    get_property(${KIND}_FIGURES GLOBAL PROPERTY ${KIND}_FIGURES)
    get_property(${KIND}_KEPT GLOBAL PROPERTY ${KIND}_KEPT)
    string(TOLOWER ${KIND} KIND_OF)
    add_custom_target(${KIND_OF}-figures DEPENDS ${${KIND}_FIGURES})
endforeach()
set(M68K_KEPT)
add_custom_target(m68k-figures DEPENDS ${M68K_FIGURES})
function(figures TARGET)                                # and the kinds it prints
    set(PRINTED)
    set(KEPT_SO)
    foreach(KIND ${ARGN})
        if(NOT ${KIND}_FIGURES)                         # a kind that has nothing to print was not said: it is not left out
            message(FATAL_ERROR "the target ${TARGET} has no figure of the kind ${KIND} to print")
        endif()
        list(APPEND PRINTED ${${KIND}_FIGURES})
        list(APPEND KEPT_SO ${${KIND}_KEPT})
    endforeach()
    add_custom_target(${TARGET} COMMAND bench_check table ${PRINTED} ${KEPT_SO})
    foreach(KIND ${ARGN})
        string(TOLOWER ${KIND} OF)
        add_dependencies(${TARGET} ${OF}-figures)
    endforeach()
endfunction()
figures(bench-draw DRAW)
figures(bench-dither DITHER)
figures(bench-gray GRAY)
figures(bench-view VIEW)
figures(bench-io IO)
figures(bench-m68k M68K)
figures(bench DRAW DITHER GRAY VIEW IO M68K)

# The 16-bit machine on soc.v with single-port RAM, live 60.15 Hz raster
# scanout (15.6672 MHz dot rate, 704 by 370 frame, 512 by 342 active) and
# blocks moved over the 16-bit parcel ring: bench-scanout.
if(16 IN_LIST MACHINES)
    function(scanout_bench TAG LABEL MUXED VNUM VDEN MSEC_CLK)
        set(B ${BB}/scanout-${TAG})
        set(NUC ${BUILD}/ring-16/nuc.hex)
        set(VM_NUC ${BUILD}/16/nuc.hex)
        set(TOLD -CFLAGS "-DW=16 -DAB=16 -DLAT=1 -DMSEC=${MSEC_CLK} -DDISP_W=512 -DDISP_H=342 -DDISP_BASE=0x8000")
        add_custom_command(
                OUTPUT            ${B}/tb_soc ${B}/mem.hex
                COMMAND           ${MKDIR} ${B}
                COMMAND           memimage ${NUC} ${B} 16
                COMMAND           ${VERILATED} ${TOLD} --cc ${SOC_VERILOG} --top-module soc
                                    -GW=16 -GAB=16 -GLAT=1 -GMSEC=${MSEC_CLK}
                                    -GDISP_W=512 -GDISP_H=342 -GSINGLE_PORT=1 -GMUXED=${MUXED}
                                    -GVNUM=${VNUM} -GVDEN=${VDEN} -GINPUT=0
                                    "-GINIT=\"${B}/mem.hex\""
                                    --exe ${RTL}/tb_soc.cpp --Mdir ${B}/soc -o ../tb_soc --build -j 4 > ${B}/tb_soc.log 2>&1
                WORKING_DIRECTORY ${RTL}
                COMMENT           "The 16-bit single-port scanout system ${TAG} (${B}/tb_soc.log)"
                DEPENDS           ${SOC_RTL_DEPENDS} rtl/tb_soc.cpp memimage machine-ring-16 ${NUC}
                VERBATIM)

        set(JD ${B}/draw)
        add_custom_command(
                OUTPUT            ${JD}.txt
                COMMAND           ${B}/tb_soc bench ${BENCH_DISKS} ${JD}.mem < ${BENCH}/draw.fs > ${JD}.out 2> ${JD}.err
                COMMAND           hexaforth ${VM_NUC} ${BENCH_DISKS} ${JD}.vm < ${BENCH}/draw.fs > ${JD}.vm.out 2>&1
                COMMAND           bench_check ${NUC} display ${JD}.vm ${JD}.mem ${JD}.err draw "${LABEL}" text fills scrolls
                                    > ${JD}.txt 2> ${JD}.check
                COMMAND           ${REMOVE} ${JD}.mem ${JD}.vm
                DEPENDS           ${B}/tb_soc ${B}/mem.hex ${BENCH_DISK_FILES} bench_check
                                  hexaforth machine-16 ${VM_NUC} bench/draw.fs
                VERBATIM)
        set_property(GLOBAL APPEND PROPERTY SCANOUT_FIGURES ${JD}.txt)
        set_property(GLOBAL APPEND PROPERTY SCANOUT_KEPT
                     COMMAND ${KEEP} scanout-draw-${TAG} ${NUC} ${JD}.txt ${BENCH}/draw.fs)

        set(JV ${B}/view)
        add_custom_command(
                OUTPUT            ${JV}.txt
                COMMAND           ${CAT} ${BENCH}/pictures.fs ${BENCH}/view.fs ${BB}/asks-view-colour-own.fs > ${JV}.fs
                COMMAND           ${COPY} ${BB}/system.img ${JV}.img
                COMMAND           ${B}/tb_soc bench "${JV}.img,${PICTURES},${BB}/grays.img"
                                    < ${JV}.fs > ${JV}.out 2> ${JV}.err
                COMMAND           bench_check ${NUC} view ${PICTURE} own ${JV}.img ${JV}.out ${JV}.err
                                    "view colour own" "${LABEL}" > ${JV}.txt 2> ${JV}.check
                COMMAND           ${REMOVE} ${JV}.img
                DEPENDS           ${B}/tb_soc ${B}/mem.hex ${BENCH_DISK_FILES} bench_check
                                  bench/pictures.fs bench/view.fs picture ${PICTURE}
                VERBATIM)
        set_property(GLOBAL APPEND PROPERTY SCANOUT_FIGURES ${JV}.txt)
        set_property(GLOBAL APPEND PROPERTY SCANOUT_KEPT
                     COMMAND ${KEEP} scanout-view-${TAG} ${NUC} ${JV}.txt ${JV}.fs)
    endfunction()

    scanout_bench(8mhz   "16b 8MHz sp+vid"   0 156672 80000 8000)
    scanout_bench(3m7hz  "16b 3.7MHz sp+vid" 0 156672 37000 3700)
    scanout_bench(1m2hz  "16b 1.2MHz mux"    1 156672 12000 1200)
    get_property(SCANOUT_FIGURES GLOBAL PROPERTY SCANOUT_FIGURES)
    get_property(SCANOUT_KEPT GLOBAL PROPERTY SCANOUT_KEPT)
    add_custom_target(scanout-figures DEPENDS ${SCANOUT_FIGURES})
    figures(bench-scanout SCANOUT)

    # The 1979 40-pin bit-sliced ULA workstation board (rtl/soc_ula.v:
    # 4 x ula_slice4, 1 x ula_ctrl, 8 x 2148 stack SRAMs, 4 x 74LS193 stack
    # counters, 74S373 address latches, single-port 128KB memory, ula_video,
    # ula_ring_host and 10-pin 2-bit parcel ring) plus uncontended 16-bit and
    # 32-bit bit-sliced CPU drawing figures: bench-ula.
    function(ula_cpu_draw_bench NAME LABEL)
        string(REGEX MATCH "CELL_BITS=([0-9]+)" HAS "${SIZES_OF_${NAME}}")
        set(CELL ${CMAKE_MATCH_1})
        string(REGEX MATCH "ADDR_BITS=([0-9]+)" HAS "${SIZES_OF_${NAME}}")
        set(ADDR ${CMAKE_MATCH_1})
        set(B ${BB}/ula-cpu-${NAME})
        set(NUC ${BUILD}/${NAME}/nuc.hex)
        add_custom_command(
                OUTPUT            ${B}/tb_ula
                COMMAND           ${MKDIR} ${B}
                COMMAND           ${VERILATED} -CFLAGS "-DW=${CELL} -DAB=${ADDR} -DMSEC=${RTL_MSEC}"
                                    --cc ula_slice4.v ula_ctrl.v ttl_parts.v --top-module ula_test_board -GW=${CELL}
                                    --exe ${RTL}/tb_ula.cpp --Mdir ${B}/cpu -o ../tb_ula --build -j 4 > ${B}/tb_ula.log 2>&1
                WORKING_DIRECTORY ${RTL}
                COMMENT           "The ${CELL}-bit 40-pin ULA CPU benchmark binary (${B}/tb_ula.log)"
                DEPENDS           rtl/ula_slice4.v rtl/ula_ctrl.v rtl/ttl_parts.v rtl/tb_ula.cpp
                VERBATIM)
        set(JD ${B}/draw)
        add_custom_command(
                OUTPUT            ${JD}.txt
                COMMAND           ${B}/tb_ula run ${NUC} ${BENCH_DISKS} ${JD}.mem < ${BENCH}/draw.fs > ${JD}.out 2> ${JD}.err
                COMMAND           hexaforth ${NUC} ${BENCH_DISKS} ${JD}.vm < ${BENCH}/draw.fs > ${JD}.vm.out 2>&1
                COMMAND           bench_check ${NUC} display ${JD}.vm ${JD}.mem ${JD}.err draw "${LABEL}" text fills scrolls
                                    > ${JD}.txt 2> ${JD}.check
                COMMAND           ${REMOVE} ${JD}.mem ${JD}.vm
                DEPENDS           ${B}/tb_ula ${BENCH_DISK_FILES} bench_check
                                  hexaforth machine-${NAME} ${NUC} bench/draw.fs
                VERBATIM)
        set_property(GLOBAL APPEND PROPERTY ULA_FIGURES ${JD}.txt)
        set_property(GLOBAL APPEND PROPERTY ULA_KEPT
                     COMMAND ${KEEP} ula-cpu-draw-${NAME} ${NUC} ${JD}.txt ${BENCH}/draw.fs)
    endfunction()

    function(ula_board_bench TAG LABEL DIV_VAL PIX_VAL MSEC_CLK ILV_VAL SPLIT_VAL NTSC_VAL)
        set(B ${BB}/ula-board-${TAG})
        set(NUC ${BUILD}/ring-16/nuc.hex)
        set(VM_NUC ${BUILD}/16/nuc.hex)
        set(TOLD -CFLAGS "-DTOP_ULA -DCLK_DIV=${DIV_VAL} -DW=16 -DAB=16 -DLAT=1 -DMSEC=${MSEC_CLK} -DDISP_W=512 -DDISP_H=342 -DDISP_BASE=0x8000")
        add_custom_command(
                OUTPUT            ${B}/tb_soc ${B}/mem.hex
                COMMAND           ${MKDIR} ${B}
                COMMAND           memimage ${NUC} ${B} 16
                COMMAND           ${VERILATED} ${TOLD} --cc ${SOC_ULA_VERILOG} --top-module soc_ula
                                    -GAB=16 -GLAT=1 -GDIV=${DIV_VAL} -GPIX_DIV=${PIX_VAL} -GBANK_ILV=${ILV_VAL} -GSPLIT_VRAM=${SPLIT_VAL} -GNTSC=${NTSC_VAL} -GMSEC=${MSEC_CLK} -GINPUT=0
                                    "-GINIT=\"${B}/mem.hex\"" "-GPERIPH_ROM=\"${RB}/ula-hf8/rom/mem.hex\""
                                    --exe ${RTL}/tb_soc.cpp --Mdir ${B}/soc -o ../tb_soc --build -j 4 > ${B}/tb_soc.log 2>&1
                WORKING_DIRECTORY ${RTL}
                COMMENT           "The 1979 40-pin ULA board benchmark ${TAG} (${B}/tb_soc.log)"
                DEPENDS           ${SOC_ULA_DEPENDS} rtl/tb_soc.cpp memimage machine-ring-16 ${NUC}
                                  periph8-rom ${RB}/ula-hf8/rom/mem.hex
                VERBATIM)

        set(JD ${B}/draw)
        add_custom_command(
                OUTPUT            ${JD}.txt
                COMMAND           ${B}/tb_soc bench ${BENCH_DISKS} ${JD}.mem < ${BENCH}/draw.fs > ${JD}.out 2> ${JD}.err
                COMMAND           hexaforth ${VM_NUC} ${BENCH_DISKS} ${JD}.vm < ${BENCH}/draw.fs > ${JD}.vm.out 2>&1
                COMMAND           bench_check ${NUC} display ${JD}.vm ${JD}.mem ${JD}.err draw "${LABEL}" text fills scrolls
                                    > ${JD}.txt 2> ${JD}.check
                COMMAND           ${REMOVE} ${JD}.mem ${JD}.vm
                DEPENDS           ${B}/tb_soc ${B}/mem.hex ${BENCH_DISK_FILES} bench_check
                                  hexaforth machine-16 ${VM_NUC} bench/draw.fs
                VERBATIM)
        set_property(GLOBAL APPEND PROPERTY ULA_FIGURES ${JD}.txt)
        set_property(GLOBAL APPEND PROPERTY ULA_KEPT
                     COMMAND ${KEEP} ula-draw-${TAG} ${NUC} ${JD}.txt ${BENCH}/draw.fs)

        set(JV ${B}/view)
        add_custom_command(
                OUTPUT            ${JV}.txt
                COMMAND           ${CAT} ${BENCH}/pictures.fs ${BENCH}/view.fs ${BB}/asks-view-colour-own.fs > ${JV}.fs
                COMMAND           ${COPY} ${BB}/system.img ${JV}.img
                COMMAND           ${B}/tb_soc bench "${JV}.img,${PICTURES},${BB}/grays.img"
                                    < ${JV}.fs > ${JV}.out 2> ${JV}.err
                COMMAND           bench_check ${NUC} view ${PICTURE} own ${JV}.img ${JV}.out ${JV}.err
                                    "view colour own" "${LABEL}" > ${JV}.txt 2> ${JV}.check
                COMMAND           ${REMOVE} ${JV}.img
                DEPENDS           ${B}/tb_soc ${B}/mem.hex ${BENCH_DISK_FILES} bench_check
                                  bench/pictures.fs bench/view.fs picture ${PICTURE}
                VERBATIM)
        set_property(GLOBAL APPEND PROPERTY ULA_FIGURES ${JV}.txt)
        set_property(GLOBAL APPEND PROPERTY ULA_KEPT
                     COMMAND ${KEEP} ula-view-${TAG} ${NUC} ${JV}.txt ${JV}.fs)
    endfunction()

    ula_cpu_draw_bench(16 "16b 4xULA CPU")
    if(32 IN_LIST MACHINES)
        ula_cpu_draw_bench(32 "32b 8xULA CPU")
    endif()
    ula_board_bench(7m8hz    "16b ULA 7.83MHz"       4  2 7834 0 0 0)
    ula_board_bench(3m9split "16b ULA 3.92MHz 2+2"   4  1 3917 1 1 0)
    ula_board_bench(3m58ntsc "16b ULA 3.58MHz 525i"  4  1 3580 1 1 1)
    ula_board_bench(3m9hz    "16b ULA 3.92MHz"       4  1 3917 0 0 0)
    ula_board_bench(3m9ilv4  "16b ULA 3.92MHz 4bk"   4  1 3917 1 0 0)
    ula_board_bench(2m6hz    "16b ULA 2.61MHz"       6  1 2611 0 0 0)
    ula_board_bench(1m2hz    "16b ULA 1.21MHz"       13 1 1205 0 0 0)
    get_property(ULA_FIGURES GLOBAL PROPERTY ULA_FIGURES)
    get_property(ULA_KEPT GLOBAL PROPERTY ULA_KEPT)
    add_custom_target(ula-figures DEPENDS ${ULA_FIGURES})
    figures(bench-ula ULA)

    set(B_ULA_BOOT_ILV4 ${BB}/ula-boot-16-ilv4)
    set(TOLD_ULA_BOOT_ILV4 -CFLAGS "-DTOP_ULA -DCLK_DIV=4 -DW=16 -DAB=16 -DLAT=1 -DMSEC=3917 -DDISP_W=512 -DDISP_H=342 -DDISP_BASE=0x8000")
    add_custom_command(
            OUTPUT            ${B_ULA_BOOT_ILV4}/tb_soc ${B_ULA_BOOT_ILV4}/mem.hex
            COMMAND           ${MKDIR} ${B_ULA_BOOT_ILV4}
            COMMAND           memimage --rom ${BUILD}/ring-16/boot/nuc.hex ${B_ULA_BOOT_ILV4} 16
            COMMAND           ${VERILATED} ${TOLD_ULA_BOOT_ILV4} --cc ${SOC_ULA_VERILOG} --top-module soc_ula
                                -GAB=16 -GROM_CELLS=2048 -GLAT=1 -GDIV=4 -GBANK_ILV=1 -GSPLIT_VRAM=0 -GMSEC=3917 -GINPUT=1
                                "-GINIT=\"${B_ULA_BOOT_ILV4}/mem.hex\"" "-GPERIPH_ROM=\"${RB}/ula-hf8/rom/mem.hex\""
                                --exe ${RTL}/tb_soc.cpp --Mdir ${B_ULA_BOOT_ILV4}/soc -o ../tb_soc --build -j 4 > ${B_ULA_BOOT_ILV4}/tb_soc.log 2>&1
            WORKING_DIRECTORY ${RTL}
            COMMENT           "The bare-ROM 3.92 MHz unified 4-bank MK4116-2 ULA board (${B_ULA_BOOT_ILV4}/tb_soc.log)"
            DEPENDS           ${SOC_ULA_DEPENDS} rtl/tb_soc.cpp
                              memimage boot-system-ring-16 ${BUILD}/ring-16/boot/nuc.hex
                              periph8-rom ${RB}/ula-hf8/rom/mem.hex
            VERBATIM)

    set(B_ULA_BOOT_FLAT ${BB}/ula-boot-16-flat)
    set(TOLD_ULA_BOOT_FLAT -CFLAGS "-DTOP_ULA -DCLK_DIV=4 -DW=16 -DAB=16 -DLAT=1 -DMSEC=3917 -DDISP_W=512 -DDISP_H=342 -DDISP_BASE=0x8000")
    add_custom_command(
            OUTPUT            ${B_ULA_BOOT_FLAT}/tb_soc ${B_ULA_BOOT_FLAT}/mem.hex
            COMMAND           ${MKDIR} ${B_ULA_BOOT_FLAT}
            COMMAND           memimage --rom ${BUILD}/ring-16/boot/nuc.hex ${B_ULA_BOOT_FLAT} 16
            COMMAND           ${VERILATED} ${TOLD_ULA_BOOT_FLAT} --cc ${SOC_ULA_VERILOG} --top-module soc_ula
                                -GAB=16 -GROM_CELLS=2048 -GLAT=1 -GDIV=4 -GBANK_ILV=0 -GMSEC=3917 -GINPUT=1
                                "-GINIT=\"${B_ULA_BOOT_FLAT}/mem.hex\"" "-GPERIPH_ROM=\"${RB}/ula-hf8/rom/mem.hex\""
                                --exe ${RTL}/tb_soc.cpp --Mdir ${B_ULA_BOOT_FLAT}/soc -o ../tb_soc --build -j 4 > ${B_ULA_BOOT_FLAT}/tb_soc.log 2>&1
            WORKING_DIRECTORY ${RTL}
            COMMENT           "The bare-ROM 3.92 MHz flat DRAM ULA board (${B_ULA_BOOT_FLAT}/tb_soc.log)"
            DEPENDS           ${SOC_ULA_DEPENDS} rtl/tb_soc.cpp
                              memimage boot-system-ring-16 ${BUILD}/ring-16/boot/nuc.hex
                              periph8-rom ${RB}/ula-hf8/rom/mem.hex
            VERBATIM)

    set(B_ULA_BOOT6 ${BB}/ula-boot-16-div6)
    set(TOLD_ULA_BOOT6 -CFLAGS "-DTOP_ULA -DCLK_DIV=6 -DW=16 -DAB=16 -DLAT=1 -DMSEC=2611 -DDISP_W=512 -DDISP_H=342 -DDISP_BASE=0x8000")
    add_custom_command(
            OUTPUT            ${B_ULA_BOOT6}/tb_soc ${B_ULA_BOOT6}/mem.hex
            COMMAND           ${MKDIR} ${B_ULA_BOOT6}
            COMMAND           memimage --rom ${BUILD}/ring-16/boot/nuc.hex ${B_ULA_BOOT6} 16
            COMMAND           ${VERILATED} ${TOLD_ULA_BOOT6} --cc ${SOC_ULA_VERILOG} --top-module soc_ula
                                -GAB=16 -GROM_CELLS=2048 -GLAT=1 -GDIV=6 -GBANK_ILV=0 -GMSEC=2611 -GINPUT=1
                                "-GINIT=\"${B_ULA_BOOT6}/mem.hex\"" "-GPERIPH_ROM=\"${RB}/ula-hf8/rom/mem.hex\""
                                --exe ${RTL}/tb_soc.cpp --Mdir ${B_ULA_BOOT6}/soc -o ../tb_soc --build -j 4 > ${B_ULA_BOOT6}/tb_soc.log 2>&1
            WORKING_DIRECTORY ${RTL}
            COMMENT           "The bare-ROM 2.61 MHz 4116 ULA board (${B_ULA_BOOT6}/tb_soc.log)"
            DEPENDS           ${SOC_ULA_DEPENDS} rtl/tb_soc.cpp
                              memimage boot-system-ring-16 ${BUILD}/ring-16/boot/nuc.hex
                              periph8-rom ${RB}/ula-hf8/rom/mem.hex
            VERBATIM)

    set(JB_ULA ${BB}/ula-boot-time)
    set(JB_ULA_ILV4 ${BB}/ula-boot-time-ilv4)
    set(JB_ULA_FLAT ${BB}/ula-boot-time-flat)
    set(JB_ULA6 ${BB}/ula-boot-time-2m6)
    add_custom_command(
            OUTPUT            ${JB_ULA}.txt
            COMMAND           ${MKDIR} ${BB}
            COMMAND           ${COPY} ${BUILD}/ring-16/boot/desk.img ${JB_ULA}.img
            COMMAND           ${RB}/ula-boot-16/tb_soc --boot-log desktop "${JB_ULA}.img,${PICTURES}"
                                > ${JB_ULA}.txt 2> ${JB_ULA}.err
            COMMAND           ${REMOVE} ${JB_ULA}.img
            DEPENDS           verilog-ula-boot-16 ${RB}/ula-boot-16/tb_soc
                              boot-system-ring-16 ${BUILD}/ring-16/boot/desk.img pictures ${PICTURES}
            VERBATIM)
    add_custom_command(
            OUTPUT            ${JB_ULA_ILV4}.txt
            COMMAND           ${MKDIR} ${BB}
            COMMAND           ${COPY} ${BUILD}/ring-16/boot/desk.img ${JB_ULA_ILV4}.img
            COMMAND           ${B_ULA_BOOT_ILV4}/tb_soc --boot-log desktop "${JB_ULA_ILV4}.img,${PICTURES}"
                                > ${JB_ULA_ILV4}.txt 2> ${JB_ULA_ILV4}.err
            COMMAND           ${REMOVE} ${JB_ULA_ILV4}.img
            DEPENDS           ${B_ULA_BOOT_ILV4}/tb_soc ${B_ULA_BOOT_ILV4}/mem.hex
                              boot-system-ring-16 ${BUILD}/ring-16/boot/desk.img pictures ${PICTURES}
            VERBATIM)
    add_custom_command(
            OUTPUT            ${JB_ULA_FLAT}.txt
            COMMAND           ${MKDIR} ${BB}
            COMMAND           ${COPY} ${BUILD}/ring-16/boot/desk.img ${JB_ULA_FLAT}.img
            COMMAND           ${B_ULA_BOOT_FLAT}/tb_soc --boot-log desktop "${JB_ULA_FLAT}.img,${PICTURES}"
                                > ${JB_ULA_FLAT}.txt 2> ${JB_ULA_FLAT}.err
            COMMAND           ${REMOVE} ${JB_ULA_FLAT}.img
            DEPENDS           ${B_ULA_BOOT_FLAT}/tb_soc ${B_ULA_BOOT_FLAT}/mem.hex
                              boot-system-ring-16 ${BUILD}/ring-16/boot/desk.img pictures ${PICTURES}
            VERBATIM)
    add_custom_command(
            OUTPUT            ${JB_ULA6}.txt
            COMMAND           ${MKDIR} ${BB}
            COMMAND           ${COPY} ${BUILD}/ring-16/boot/desk.img ${JB_ULA6}.img
            COMMAND           ${B_ULA_BOOT6}/tb_soc --boot-log desktop "${JB_ULA6}.img,${PICTURES}"
                                > ${JB_ULA6}.txt 2> ${JB_ULA6}.err
            COMMAND           ${REMOVE} ${JB_ULA6}.img
            DEPENDS           ${B_ULA_BOOT6}/tb_soc ${B_ULA_BOOT6}/mem.hex
                              boot-system-ring-16 ${BUILD}/ring-16/boot/desk.img pictures ${PICTURES}
            VERBATIM)
    add_custom_target(ula-boot-time
            COMMAND           ${CAT} ${JB_ULA}.txt ${JB_ULA}.err ${JB_ULA_ILV4}.txt ${JB_ULA_ILV4}.err ${JB_ULA_FLAT}.txt ${JB_ULA_FLAT}.err ${JB_ULA6}.txt ${JB_ULA6}.err
            COMMAND           ${KEEP} ula-boot-time ${BUILD}/ring-16/boot/nuc.hex ${JB_ULA}.txt ${JB_ULA_ILV4}.txt ${JB_ULA_FLAT}.txt ${JB_ULA6}.txt
            DEPENDS           ${JB_ULA}.txt ${JB_ULA_ILV4}.txt ${JB_ULA_FLAT}.txt ${JB_ULA6}.txt
            VERBATIM)
endif()
