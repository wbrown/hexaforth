\ apps.fs - the applications and their pages, the front one first
meta 1 big-page  2 small-page target  require text.fs
meta 3 small-page target  require tasks.fs  require winplace.fs
meta 1 small-page target  require term.fs
meta 3 small-page target  require calc.fs
meta 1 small-page target  require see.fs
meta 3 small-page target  require edit.fs
meta 2 big-page  3 small-page target  require tiff.fs
meta 2 small-page target  require atkinson.fs
meta 2 sys-page target  require gray.fs
meta 3 big-page target  require view.fs
meta 1 small-page target  require paint.fs
W64? [if]
require mandrill.fs
[then]
meta 2 small-page target  require start.fs
