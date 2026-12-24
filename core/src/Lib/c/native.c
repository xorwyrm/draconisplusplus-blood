/* What the macOS and Windows readouts share. */
#include "native.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static _Thread_local char g_error[512];

int32_t drac_fail(int32_t code, const char *format, ...) {
    va_list args;
    va_start(args, format);
    vsnprintf(g_error, sizeof g_error, format, args);
    va_end(args);
    return -(code + 1);
}

int64_t drac_text(char *out, size_t cap, const char *text) {
    size_t length = strlen(text);
    if (cap == 0) return 0;
    if (length >= cap) length = cap - 1;
    while (length > 0 && (text[length] & 0xC0) == 0x80) length--; /* Not in the middle of a character. */
    memcpy(out, text, length);
    out[length] = 0;
    return (int64_t)length;
}

int64_t drac_native_error(char *out, size_t cap) { return drac_text(out, cap, g_error); }
