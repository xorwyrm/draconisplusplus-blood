/* Run-time plugin loading for the C interface in include/draconis_plugin.h.
 *
 * One DracLibrary owns the dlopen handle, the plugin instance and the function pointers
 * taken once at open. Every call goes through those pointers; strings keep the host's
 * buffer convention (write at most `room` bytes, return the full length needed).
 *
 * A static musl program has no dynamic loader, so this file compiles the open path out
 * there and `drac_library_supported` answers 0. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__linux__) && !defined(__GLIBC__)
#define DRAC_NO_DLOPEN 1
#endif

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static void *open_library(const char *path) {
    wchar_t *wide = malloc((strlen(path) + 1) * sizeof *wide);
    if (wide == NULL) return NULL;
    MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, (int)strlen(path) + 1);
    for (wchar_t *c = wide; *c != 0; c++)
        if (*c == L'/') *c = L'\\'; /* LoadLibraryEx only takes these. */
    /* Its own folder too, for the libraries it needs. */
    HMODULE library = LoadLibraryExW(wide, NULL, LOAD_LIBRARY_SEARCH_DEFAULT_DIRS | LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR);
    free(wide);
    return library;
}

static void *dlsym(void *library, const char *name) { return (void *)GetProcAddress(library, name); }
/* A library stays loaded: Blood's runtime in it has a callback that Windows calls when the program ends. */
static void dlclose(void *library) { (void)library; }

static const char *dlerror(void) {
    static char text[256];
    DWORD code = GetLastError();
    DWORD length = FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, code, 0, text, sizeof text, NULL);
    while (length > 0 && (text[length - 1] == '\r' || text[length - 1] == '\n')) text[--length] = 0;
    if (length == 0) snprintf(text, sizeof text, "error %lu", code);
    return text;
}
#elif !defined(DRAC_NO_DLOPEN)
#include <dlfcn.h>

static void *open_library(const char *path) {
#ifdef __APPLE__
    return dlopen(path, RTLD_LAZY | RTLD_NODELETE);
#else
    return dlopen(path, RTLD_LAZY);
#endif
}
#endif

#define DRAC_PLUGIN_ABI_VERSION 4u

typedef struct DracLibrary {
    void *dl;
    void *instance;
    void (*destroy)(void *);
    void (*shutdown)(void *);
    int64_t (*metadata)(void *, uint8_t *, size_t);
    int32_t (*set_config)(void *, const uint8_t *, size_t);
    int32_t (*is_enabled)(void *);
    int32_t (*start)(void *, const uint8_t *, size_t, bool);
    int64_t (*error)(void *, uint8_t *, size_t);
    int32_t (*collect)(void *);
    int64_t (*reading)(void *, uint8_t *, size_t);
    int32_t (*format)(void *, const uint8_t *, size_t);
    int64_t (*formatted)(void *, uint8_t *, size_t);
} DracLibrary;

/* The last open failure; the host is single-threaded, so one buffer serves every open.
 * The host asks with a buffer and the full length is returned, as for plugin texts. */
static char g_open_error[1024];
static size_t g_open_error_len;
static int32_t g_open_code;

/* 0 = InternalError, 1 = NotSupported. */
static void set_open_error(int32_t code, const char *message) {
    g_open_code = code;
    size_t len = strlen(message);
    if (len >= sizeof g_open_error) len = sizeof g_open_error - 1;
    memcpy(g_open_error, message, len);
    g_open_error[len] = '\0';
    g_open_error_len = len;
}

int32_t drac_library_supported(void) {
#if defined(DRAC_NO_DLOPEN)
    return 0;
#else
    return 1;
#endif
}

int64_t drac_library_open_error(uint8_t *out, size_t room) {
    size_t take = g_open_error_len < room ? g_open_error_len : room;
    if (take > 0 && out != NULL) memcpy(out, g_open_error, take);
    return (int64_t)g_open_error_len;
}

int32_t drac_library_open_code(void) { return g_open_code; }

#if defined(DRAC_NO_DLOPEN)

uint64_t drac_library_open(const uint8_t *path, size_t path_len, const uint8_t *name, size_t name_len) {
    (void)path;
    (void)path_len;
    (void)name;
    (void)name_len;
    set_open_error(1, "This build can't load plugins at run time");
    return 0;
}

void drac_library_close(uint64_t handle, int32_t shutdown_first) {
    (void)handle;
    (void)shutdown_first;
}

int64_t drac_library_metadata(uint64_t handle, uint8_t *out, size_t room) {
    (void)handle;
    (void)out;
    (void)room;
    return 0;
}

int32_t drac_library_set_config(uint64_t handle, const uint8_t *settings, size_t settings_len) {
    (void)handle;
    (void)settings;
    (void)settings_len;
    return 4;
}

int32_t drac_library_is_enabled(uint64_t handle) {
    (void)handle;
    return 0;
}

int32_t drac_library_start(uint64_t handle,
                           const uint8_t *context,
                           size_t context_len,
                           bool ignore_cache) {
    (void)handle;
    (void)context;
    (void)context_len;
    (void)ignore_cache;
    return 4;
}

int64_t drac_library_error(uint64_t handle, uint8_t *out, size_t room) {
    (void)handle;
    (void)out;
    (void)room;
    return 0;
}

int32_t drac_library_collect(uint64_t handle) {
    (void)handle;
    return 4;
}

int64_t drac_library_reading(uint64_t handle, uint8_t *out, size_t room) {
    (void)handle;
    (void)out;
    (void)room;
    return 0;
}

int32_t drac_library_format(uint64_t handle, const uint8_t *request, size_t request_len) {
    (void)handle;
    (void)request;
    (void)request_len;
    return 4;
}

int64_t drac_library_formatted(uint64_t handle, uint8_t *out, size_t room) {
    (void)handle;
    (void)out;
    (void)room;
    return 0;
}

#else

static int take_symbol(void *dl, const char *name, void *out, size_t out_size) {
    void *sym = dlsym(dl, name);
    if (sym == NULL || out_size != sizeof sym) return 0;
    memcpy(out, &sym, sizeof sym);
    return 1;
}

static int load_symbol(void *dl, const char *name, void *out, size_t out_size) {
    if (take_symbol(dl, name, out, out_size)) return 1;
    char message[256];
    snprintf(message, sizeof message, "Failed to find '%s' function in plugin.", name);
    set_open_error(0, message);
    return 0;
}

uint64_t drac_library_open(const uint8_t *path, size_t path_len, const uint8_t *name, size_t name_len) {
    g_open_error[0] = '\0';
    g_open_error_len = 0;
    g_open_code = 0;

    char *cpath = malloc(path_len + 1);
    if (cpath == NULL) {
        set_open_error(0, "Out of memory");
        return 0;
    }
    memcpy(cpath, path, path_len);
    cpath[path_len] = '\0';

    void *dl = open_library(cpath);
    if (dl == NULL) {
        const char *why = dlerror();
        const char *shown = path != NULL ? (const char *)path : "";
        char message[1024];
        snprintf(message, sizeof message, "Failed to load shared library '%.*s': %s", (int)path_len, shown,
                 why != NULL ? why : "unknown error");
        free(cpath);
        set_open_error(0, message);
        return 0;
    }
    free(cpath);

    uint32_t (*abi)(void) = NULL;
    if (!take_symbol(dl, "DracPluginAbiVersion", &abi, sizeof abi) || abi == NULL || abi() != DRAC_PLUGIN_ABI_VERSION) {
        dlclose(dl);
        set_open_error(1, "Plugin ABI mismatch; rebuild the plugin with this SDK and toolchain");
        return 0;
    }

    DracLibrary *lib = calloc(1, sizeof *lib);
    if (lib == NULL) {
        dlclose(dl);
        set_open_error(0, "Out of memory");
        return 0;
    }
    lib->dl = dl;

    void *(*create)(void) = NULL;
    if (!load_symbol(dl, "CreatePlugin", &create, sizeof create)) goto fail;
    if (!load_symbol(dl, "DestroyPlugin", &lib->destroy, sizeof lib->destroy)) goto fail;
    if (!load_symbol(dl, "DracPluginMetadata", &lib->metadata, sizeof lib->metadata)) goto fail;
    if (!load_symbol(dl, "DracPluginSetConfig", &lib->set_config, sizeof lib->set_config)) goto fail;
    if (!load_symbol(dl, "DracPluginIsEnabled", &lib->is_enabled, sizeof lib->is_enabled)) goto fail;
    if (!load_symbol(dl, "DracPluginStart", &lib->start, sizeof lib->start)) goto fail;
    if (!load_symbol(dl, "DracPluginError", &lib->error, sizeof lib->error)) goto fail;
    if (!load_symbol(dl, "DracPluginShutdown", &lib->shutdown, sizeof lib->shutdown)) goto fail;
    if (!load_symbol(dl, "DracPluginCollect", &lib->collect, sizeof lib->collect)) goto fail;
    if (!load_symbol(dl, "DracPluginReading", &lib->reading, sizeof lib->reading)) goto fail;
    if (!load_symbol(dl, "DracPluginFormat", &lib->format, sizeof lib->format)) goto fail;
    if (!load_symbol(dl, "DracPluginFormatted", &lib->formatted, sizeof lib->formatted)) goto fail;
    g_open_error[0] = '\0';
    g_open_error_len = 0;
    g_open_code = 0;

    lib->instance = create();
    if (lib->instance == NULL) {
        char message[512];
        const char *shown = name != NULL ? (const char *)name : "";
        snprintf(message, sizeof message, "Failed to create plugin '%.*s'", (int)name_len, shown);
        set_open_error(0, message);
        goto fail;
    }
    return (uint64_t)(uintptr_t)lib;

fail:
    if (lib->dl != NULL) dlclose(lib->dl);
    free(lib);
    return 0;
}


void drac_library_close(uint64_t handle, int32_t shutdown_first) {
    DracLibrary *lib = (DracLibrary *)(uintptr_t)handle;
    if (lib == NULL) return;
    if (shutdown_first != 0 && lib->shutdown != NULL) lib->shutdown(lib->instance);
    if (lib->destroy != NULL) lib->destroy(lib->instance);
    if (lib->dl != NULL) dlclose(lib->dl);
    free(lib);
}

int64_t drac_library_metadata(uint64_t handle, uint8_t *out, size_t room) {
    DracLibrary *lib = (DracLibrary *)(uintptr_t)handle;
    if (lib == NULL) return 0;
    return lib->metadata(lib->instance, out, room);
}

int32_t drac_library_set_config(uint64_t handle, const uint8_t *settings, size_t settings_len) {
    DracLibrary *lib = (DracLibrary *)(uintptr_t)handle;
    if (lib == NULL) return 4;
    return lib->set_config(lib->instance, settings, settings_len);
}

int32_t drac_library_is_enabled(uint64_t handle) {
    DracLibrary *lib = (DracLibrary *)(uintptr_t)handle;
    if (lib == NULL) return 0;
    return lib->is_enabled(lib->instance);
}

int32_t drac_library_start(uint64_t handle,
                           const uint8_t *context,
                           size_t context_len,
                           bool ignore_cache) {
    DracLibrary *lib = (DracLibrary *)(uintptr_t)handle;
    if (lib == NULL) return 4;
    return lib->start(lib->instance, context, context_len, ignore_cache);
}

int64_t drac_library_error(uint64_t handle, uint8_t *out, size_t room) {
    DracLibrary *lib = (DracLibrary *)(uintptr_t)handle;
    if (lib == NULL) return 0;
    return lib->error(lib->instance, out, room);
}

int32_t drac_library_collect(uint64_t handle) {
    DracLibrary *lib = (DracLibrary *)(uintptr_t)handle;
    if (lib == NULL) return 4;
    return lib->collect(lib->instance);
}

int64_t drac_library_reading(uint64_t handle, uint8_t *out, size_t room) {
    DracLibrary *lib = (DracLibrary *)(uintptr_t)handle;
    if (lib == NULL) return 0;
    return lib->reading(lib->instance, out, room);
}

int32_t drac_library_format(uint64_t handle, const uint8_t *request, size_t request_len) {
    DracLibrary *lib = (DracLibrary *)(uintptr_t)handle;
    if (lib == NULL) return 4;
    return lib->format(lib->instance, request, request_len);
}

int64_t drac_library_formatted(uint64_t handle, uint8_t *out, size_t room) {
    DracLibrary *lib = (DracLibrary *)(uintptr_t)handle;
    if (lib == NULL) return 0;
    return lib->formatted(lib->instance, out, room);
}

#endif
