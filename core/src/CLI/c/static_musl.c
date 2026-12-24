/* What a static musl build does differently.
 *
 * musl has no __libc_single_threaded, so Blood's runtime assumes a static musl process already has
 * threads and byte-scans all of /proc/self/environ at startup. Its first question comes from the
 * first allocation, before anything could have started a thread: answer that one truthfully. Later
 * ones, and every other name, get the "not found" a static program always gets from dlsym. */
#include <features.h>

#ifndef __GLIBC__
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

static const char single_threaded = 1;
static int asked;

void *__dlsym(void *restrict handle, const char *restrict name, void *restrict caller) {
    (void)handle;
    (void)caller;
    if (strcmp(name, "__libc_single_threaded") != 0) return NULL;
    return __atomic_exchange_n(&asked, 1, __ATOMIC_RELAXED) == 0 ? (void *)&single_threaded : NULL;
}

/* musl's allocator maps and faults a fresh page for nearly every block a short run needs. Serve the
 * first of them from one block instead; a run that needs more gets musl's allocator. */
void *__libc_malloc_impl(size_t);
void *__libc_realloc(void *, size_t);
void __libc_free(void *);

enum { ARENA = 256 * 1024, UNIT = 16 };
static _Alignas(4096) char arena[ARENA];
static size_t used;

/* Each block follows a UNIT that holds its size. */
static size_t *size_of(void *p) { return (size_t *)((char *)p - UNIT); }
static int in_arena(void *p) { return (uintptr_t)p - (uintptr_t)arena < ARENA; }
static size_t rounded(size_t n) { return n ? (n + UNIT - 1) & ~(size_t)(UNIT - 1) : UNIT; }

void *malloc(size_t n) {
    size_t at = __atomic_load_n(&used, __ATOMIC_RELAXED);
    while (n <= ARENA / 2 && at + UNIT + rounded(n) <= ARENA) {
        if (__atomic_compare_exchange_n(&used, &at, at + UNIT + rounded(n), 1, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {
            void *p = arena + at + UNIT;
            *size_of(p) = rounded(n);
            return p;
        }
    }
    return __libc_malloc_impl(n);
}

/* The last block can be handed back or resized in place; others stay until exit. */
static int resize_last(void *p, size_t n) {
    size_t start = (size_t)((char *)p - arena), end = start + *size_of(p);
    return n <= ARENA && start + n <= ARENA
        && __atomic_compare_exchange_n(&used, &end, start + n, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED);
}

void free(void *p) {
    if (!p) return;
    if (in_arena(p)) resize_last(p, 0);
    else __libc_free(p);
}

void *realloc(void *p, size_t n) {
    if (!p) return malloc(n);
    if (!in_arena(p)) return __libc_realloc(p, n);
    size_t have = *size_of(p);
    if (n <= have) return p;
    if (resize_last(p, rounded(n))) {
        *size_of(p) = rounded(n);
        return p;
    }
    void *q = malloc(n);
    if (q) memcpy(q, p, have);
    return q;
}

void *calloc(size_t count, size_t size) {
    size_t n;
    if (__builtin_mul_overflow(count, size, &n)) {
        errno = ENOMEM;
        return NULL;
    }
    void *p = malloc(n);
    if (p) memset(p, 0, n);
    return p;
}
#endif
