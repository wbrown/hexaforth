\ apps.fs - the applications and their pages, the front one first
meta 1 sys-page target  require text.fs
require tasks.fs  require winplace.fs
require term.fs
meta 3 small-page target  require calc.fs
meta 3 sys-page target  require see.fs
meta 1 sys-page target  require edit.fs
meta 2 sys-page target  require tiff.fs
require atkinson.fs  require gray.fs
meta 3 big-page target  require view.fs
meta 3 small-page 2 big-page target  require paint.fs
W64? [if]
meta 3 big-page target  require mandrill.fs
[then]
meta 1 sys-page target  require virtio-input.fs
require start.fs
