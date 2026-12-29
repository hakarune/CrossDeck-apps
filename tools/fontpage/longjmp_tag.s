# The WebAssembly tag that setjmp and longjmp use, which Zig's C library leaves out.
.globl __c_longjmp
.tagtype __c_longjmp i32
__c_longjmp:
