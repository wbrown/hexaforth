\ five-more.fs - a source that requires another of its disk's,
\ twice, for test/boot_test.c.

require second.fs
require second.fs
header six : six-of ( -- n ) second 1+ ;
