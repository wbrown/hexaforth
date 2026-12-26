\ apps.fs - the applications and their pages; a disk's block 1
meta 2 big-page  3 small-page target  require tiff.fs
meta 2 small-page target  require atkinson.fs
meta 1 big-page target  require text.fs
meta 1 small-page target  require term.fs
meta 3 small-page target  require edit.fs
meta 1 small-page target  require see.fs
meta 2 sys-page target  require gray.fs
meta 3 big-page target  require view.fs
meta 3 small-page target  require calc.fs
meta 1 small-page target  require paint.fs
W64? [if]
require virtio.fs  require virtio-input.fs  require mandrill.fs
[then]
meta 2 small-page target  require desk.fs
