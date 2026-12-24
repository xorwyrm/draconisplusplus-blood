/* Replaces this process with `path`, keeping its arguments byte for byte. When it can't, says so on
 * stderr, since the readout that needed it just goes missing, and returns errno. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int drac_become(const char *path) {
    int fd = open("/proc/self/cmdline", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return errno;
    char *text = NULL;
    size_t size = 0, room = 0;
    for (;;) {
        if (room - size < 4096) {
            room += 65536;
            char *more = realloc(text, room + 1);
            if (!more) return ENOMEM;
            text = more;
        }
        ssize_t got = read(fd, text + size, room - size);
        if (got < 0 && errno == EINTR) continue;
        if (got < 0) return errno;
        if (got == 0) break;
        size += (size_t)got;
    }
    text[size] = 0;
    size_t count = 0;
    for (size_t i = 0; i < size; i++) count += text[i] == 0;
    char **args = calloc(count + 2, sizeof *args);
    if (!args) return ENOMEM;
    size_t n = 0;
    for (size_t at = 0; at < size; n++) {
        args[n] = text + at;
        while (at < size && text[at]) at++;
        at++;
    }
    args[0] = (char *)path;
    execv(path, args);
    int code = errno;
    dprintf(2, "draconis-blood: can't start %s, which belongs beside this program: %s\n", path, strerror(code));
    return code;
}
