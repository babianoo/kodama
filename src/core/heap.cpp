#include "core/heap.h"

// Any header of the C library's defines __GLIBC__ where that's glibc
#include <cstdlib>

#ifdef __GLIBC__
#include <malloc.h>
#endif

void return_big_blocks(){
#ifdef __GLIBC__
    // glibc's own starting value. Setting it is what stops it from growing.
    mallopt(M_MMAP_THRESHOLD, 128 * 1024);
#endif
}

void return_free_memory(){
#ifdef __GLIBC__
    malloc_trim(0);
#endif
}
