#ifndef LFA_ALLOC_CHECK_H
#define LFA_ALLOC_CHECK_H
#include <stdlib.h>
#include <stddef.h>
void *lfa_test_malloc(size_t);
void *lfa_test_calloc(size_t, size_t);
void *lfa_test_realloc(void *, size_t);
void lfa_test_free(void *);
size_t lfa_test_live(void);
size_t lfa_test_peak(void);
void lfa_test_fail_after(long);
#ifndef LFA_ALLOC_IMPLEMENTATION
#define malloc lfa_test_malloc
#define calloc lfa_test_calloc
#define realloc lfa_test_realloc
#define free lfa_test_free
#endif
#endif
