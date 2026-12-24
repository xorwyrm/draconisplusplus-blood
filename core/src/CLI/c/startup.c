/* Blood's first allocation looks for BLOOD_THREADS byte by byte through every environment entry,
 * which costs more than most readouts. Nothing here uses its thread pool, so put the answer first. */
extern char **environ;

enum { MAX = 1024 };
static char *entries[MAX + 2];

__attribute__((constructor)) static void answer_first(void) {
    if (!environ) return;
    int n = 0;
    while (environ[n])
        if (++n > MAX) return;
    entries[0] = "BLOOD_THREADS=1";
    for (int i = 0; i < n; i++) entries[i + 1] = environ[i];
    environ = entries;
}
