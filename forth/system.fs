\ system.fs - blocks, the display, devices and the desktop
\
\ The order of this list is the order code is laid in.
\   the kernel's upper half   what other pages call most (nearby)
\   page 1                    what compiles
\   the next                  what draws
\   the one after             windows, and the applications that
\                             are used with them
\   after them                the other applications (apps.fs)

meta
: big-page ( n -- ) small if drop else sys-page then ;
: small-page ( n -- ) small if sys-page else drop then ;
: small-first ( -- ) small if 1 code-page then ;
target

\ ---- page 1, after the peephole and placement.fs: what compiles

include machine.fs      \ device registers, and memory above the image
include blocks.fs       \ block interface, BLOCK UPDATE FLUSH LOAD
include literals.fs     \ numbers, characters and strings in source
include conditional.fs  \ [if] [else] [then]
include divide.fs       \ / mod
include macros.fs       \ :: on the machine
include pixels.fs       \ pictures and rows of pixels in source
include names.fs        \ names source uses that the kernel has not
include image.fs        \ what the image says of itself

\ ---- tables, which are data and which no page calls

meta 1 sys-page target

include mono.fs         \ the fonts: what the applications write in,
include sans.fs         \ and what titles and the menu are in
include spin.fs         \ the disk light in the menu bar
include keymap.fs       \ key codes to ASCII
meta
:: SYSTEM-FONT s" mono" evaluate ;  \ plain-font, display.fs
target

\ ---- what draws

meta 0 sys-page target

include display.fs      \ the display: a bitmap in memory, and text on it
nearby
include region.fs       \ shapes that are not rectangles, to clip to
include gfx.fs          \ rectangles, and text from the output words
nearby-end
include shapes.fs       \ ovals, lines and polygons

\ ---- the page after: windows, and where a boot's code goes on

meta 1 sys-page target

include wm.fs           \ windows, pointer, event loop
require virtio.fs      \ what the drivers of virtio devices share

\ ---- page 1 again

meta 1 code-page target

include files.fs        \ a source of the disk's by its label, and a file's own names

\ ---- with the windows again

meta 1 sys-page target

include console.fs      \ the screen as the console, and the boot from a disk

\ apps.fs's names are counted, for the order the image's headers
\ are searched in (cross.fs)
BOOTING? [if]
says apps.fs
[else]
include apps.fs
[then]

include folds.fs        \ the peephole's rules: a table

\ after all the other data
include-fused           \ fused.fs: instructions as words, for the decompiler

meta t' hdp0 t' tstamp name-tables target
