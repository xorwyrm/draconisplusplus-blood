/* Blood has no CPUID intrinsic. */
#include <string.h>

#if defined(__i386__) || defined(__x86_64__)
#include <cpuid.h>

/* The brand string into out[48]: 1 when read, 0 when this CPU has none. */
int drac_cpu_brand(char *out) {
    unsigned r[4];
    if (__get_cpuid_max(0x80000000, 0) < 0x80000004) return 0;
    for (unsigned i = 0; i < 3; i++) {
        __cpuid(0x80000002 + i, r[0], r[1], r[2], r[3]);
        memcpy(out + i * 16, r, sizeof r);
    }
    return 1;
}
#else
/* -1: no CPUID on this architecture. */
int drac_cpu_brand(char *out) {
    (void)out;
    return -1;
}
#endif
