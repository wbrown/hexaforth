\ video.fs - asymmetric pixels, proportional and mono text, pattern
\ fills and scrolling, to compare scanned-out CRT pixels with vm.c

display-init
false 0 0 1 1 fill-rect
false 15 0 1 1 fill-rect
false 31 0 1 1 fill-rect
false fb-w @ 1- 0 1 1 fill-rect
false fb-w @ 1- fb-h @ 1- 1 1 fill-rect
false 1 2 3 5 fill-rect
p-gray pattern !  24 18 220 96 pat-rect
create vmsg ," Hexaforth 1979 raster scanout 0123456789"
sans font !  vmsg ctext 32 44 draw-chars
mono font !  vmsg ctext 32 68 draw-chars
24 18 200 80 0 -12 scroll-rect
bye
