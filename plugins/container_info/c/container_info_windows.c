/* The Windows half of container_info.cpp: the Docker named pipe and the WSL Containers COM API.
 * ole32 and wslcsdk are loaded when first used; COM interfaces are called by method position. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- Docker named pipe ---------------------------------------------------------------------- */

typedef struct {
    HANDLE handle;
    HANDLE event;
    OVERLAPPED overlapped;
} ci_pipe;

static int64_t pipe_io(ci_pipe *pipe, int reading, void *buffer, size_t length, int32_t timeout_ms, uint32_t *error) {
    if (length > 0xFFFFFFFFu) length = 0xFFFFFFFFu;
    memset(&pipe->overlapped, 0, sizeof pipe->overlapped);
    ResetEvent(pipe->event);
    pipe->overlapped.hEvent = pipe->event;
    DWORD transferred = 0;
    BOOL ok = reading ? ReadFile(pipe->handle, buffer, (DWORD)length, &transferred, &pipe->overlapped)
                      : WriteFile(pipe->handle, buffer, (DWORD)length, &transferred, &pipe->overlapped);
    if (!ok) {
        DWORD err = GetLastError();
        if (err != ERROR_IO_PENDING) {
            *error = err;
            return -1;
        }
        DWORD wait = WaitForSingleObject(pipe->event, timeout_ms < 0 ? INFINITE : (DWORD)timeout_ms);
        if (wait != WAIT_OBJECT_0) {
            DWORD wait_error = wait == WAIT_TIMEOUT ? ERROR_TIMEOUT : GetLastError();
            CancelIo(pipe->handle);
            DWORD ignored = 0;
            GetOverlappedResult(pipe->handle, &pipe->overlapped, &ignored, TRUE);
            *error = wait_error;
            return -1;
        }
        if (!GetOverlappedResult(pipe->handle, &pipe->overlapped, &transferred, FALSE)) {
            *error = (uint32_t)GetLastError();
            return -1;
        }
    }
    *error = 0;
    return (int64_t)transferred;
}

static void pipe_free(ci_pipe *pipe) {
    if (!pipe) return;
    CloseHandle(pipe->handle);
    if (pipe->event) CloseHandle(pipe->event);
    free(pipe);
}

/* One read from the Docker named pipe. `handle` 0 opens it and writes `request`; a negative
 * `timeout_ms` closes it. Returns the bytes read, 0 at EOF, or -1 open, -2 write, -3 read. */
int64_t drac_container_pipe_get(uint64_t handle, const uint8_t *path, size_t path_len, const uint8_t *request,
                                size_t request_len, int32_t timeout_ms, uint8_t *buffer, size_t buffer_len,
                                uint64_t *next, uint32_t *error) {
    *next = 0;
    *error = 0;
    if (timeout_ms < 0) {
        pipe_free((ci_pipe *)(uintptr_t)handle);
        return 0;
    }
    ULONGLONG deadline = GetTickCount64() + (timeout_ms > 0 ? (ULONGLONG)timeout_ms : 0);
    ci_pipe *pipe = (ci_pipe *)(uintptr_t)handle;
    if (!pipe) {
        if (path_len == 0 || path_len > 0x7FFFFFFF) {
            *error = ERROR_INVALID_PARAMETER;
            return -1;
        }
        int wide_length = MultiByteToWideChar(CP_UTF8, 0, (const char *)path, (int)path_len, NULL, 0);
        if (wide_length <= 0) {
            *error = (uint32_t)GetLastError();
            return -1;
        }
        wchar_t *wide = malloc(((size_t)wide_length + 1) * sizeof *wide);
        if (!wide) {
            *error = ERROR_NOT_ENOUGH_MEMORY;
            return -1;
        }
        MultiByteToWideChar(CP_UTF8, 0, (const char *)path, (int)path_len, wide, wide_length);
        wide[wide_length] = 0;

        int32_t connect_ms = timeout_ms < 350 ? timeout_ms : 350;
        ULONGLONG connect_deadline = GetTickCount64() + (connect_ms > 0 ? (ULONGLONG)connect_ms : 0);
        HANDLE opened = INVALID_HANDLE_VALUE;
        DWORD last = 0;
        for (;;) {
            opened = CreateFileW(wide, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
            if (opened != INVALID_HANDLE_VALUE) break;
            last = GetLastError();
            if (last != ERROR_PIPE_BUSY) break;
            ULONGLONG now = GetTickCount64();
            if (now >= connect_deadline) break;
            DWORD remaining = (DWORD)(connect_deadline - now);
            if (!WaitNamedPipeW(wide, remaining)) {
                last = GetLastError();
                if (last != ERROR_SEM_TIMEOUT) break;
                last = ERROR_PIPE_BUSY;
                break;
            }
        }
        free(wide);
        if (opened == INVALID_HANDLE_VALUE) {
            *error = last;
            return -1;
        }
        DWORD mode = PIPE_READMODE_BYTE;
        SetNamedPipeHandleState(opened, &mode, NULL, NULL);
        pipe = calloc(1, sizeof *pipe);
        if (!pipe) {
            CloseHandle(opened);
            *error = ERROR_NOT_ENOUGH_MEMORY;
            return -1;
        }
        pipe->handle = opened;
        pipe->event = CreateEventW(NULL, TRUE, FALSE, NULL);
        if (!pipe->event) {
            *error = (uint32_t)GetLastError();
            pipe_free(pipe);
            return -1;
        }
        size_t off = 0;
        while (off < request_len) {
            ULONGLONG now = GetTickCount64();
            if (now >= deadline) {
                pipe_free(pipe);
                *error = ERROR_TIMEOUT;
                return -2;
            }
            DWORD remaining = (DWORD)(deadline - now);
            int64_t written = pipe_io(pipe, 0, (void *)(request + off), request_len - off, (int32_t)remaining, error);
            if (written <= 0) {
                if (written == 0) *error = 0;
                pipe_free(pipe);
                return -2;
            }
            off += (size_t)written;
        }
    }

    if (buffer_len == 0) {
        pipe_free(pipe);
        *error = ERROR_INVALID_PARAMETER;
        return -3;
    }
    ULONGLONG now = GetTickCount64();
    if (now >= deadline) {
        pipe_free(pipe);
        *error = ERROR_TIMEOUT;
        return -3;
    }
    DWORD remaining = (DWORD)(deadline - now);
    int64_t got = pipe_io(pipe, 1, buffer, buffer_len, (int32_t)remaining, error);
    if (got < 0) {
        if (*error == ERROR_BROKEN_PIPE || *error == ERROR_PIPE_NOT_CONNECTED || *error == ERROR_NO_DATA) {
            pipe_free(pipe);
            *error = 0;
            return 0;
        }
        pipe_free(pipe);
        return -3;
    }
    if (got == 0) {
        pipe_free(pipe);
        return 0;
    }
    *next = (uint64_t)(uintptr_t)pipe;
    return got;
}

/* ---- WSL Containers ------------------------------------------------------------------------- */

typedef struct {
    uint32_t Major;
    uint32_t Minor;
    uint32_t Revision;
} wslc_version;

typedef struct {
    uint32_t Flags;
    int32_t Limit;
    const void *Filters;
    uint32_t FiltersCount;
} wslc_list_options;

typedef struct {
    char Name[256];
    char Image[256];
    char Id[65];
    uint64_t StateChangedAt;
    uint64_t CreatedAt;
    uint32_t State;
} wslc_container_entry;

typedef struct {
    uint32_t SessionId;
    uint32_t CreatorPid;
    wchar_t DisplayName[256];
    wchar_t Sid[257];
} wslc_session_entry;

typedef struct {
    char version[64];
    char endpoint[64];
    char error[512];
    uint64_t running;
    uint64_t total;
    uint8_t available;
    uint8_t active;
} wsl_info;

static const GUID CLSID_WSLCSessionManager = {
    0xa9b7a1b9, 0x0671, 0x405c, { 0x95, 0xf1, 0xe0, 0x61, 0x2c, 0xb4, 0xce, 0x8f }
};
static const GUID IID_IWSLCSessionManager = {
    0x82a7abc8, 0x6b50, 0x43fc, { 0xab, 0x96, 0x15, 0xfb, 0xbe, 0x7e, 0x87, 0x60 }
};

typedef HRESULT(WINAPI *co_init_fn)(void *, DWORD);
typedef void(WINAPI *co_uninit_fn)(void);
typedef HRESULT(WINAPI *co_create_fn)(const GUID *, void *, DWORD, const GUID *, void **);
typedef void(WINAPI *co_free_fn)(void *);
typedef HRESULT(WINAPI *co_proxy_fn)(void *, DWORD, DWORD, void *, DWORD, DWORD, void *, DWORD);
typedef HRESULT(WINAPI *wslc_get_version_fn)(wslc_version *);

typedef HRESULT(STDMETHODCALLTYPE *manager_get_version_fn)(void *, wslc_version *);
typedef HRESULT(STDMETHODCALLTYPE *manager_list_sessions_fn)(void *, wslc_session_entry **, uint32_t *);
typedef HRESULT(STDMETHODCALLTYPE *manager_open_session_fn)(void *, uint32_t, void **);
typedef HRESULT(STDMETHODCALLTYPE *session_list_containers_fn)(void *, const wslc_list_options *, wslc_container_entry **,
                                                               uint32_t *, void **, uint32_t *);
typedef uint32_t(STDMETHODCALLTYPE *com_release_fn)(void *);

static void **com_vtable(void *object) {
    return *(void ***)object;
}

static void com_release(void *object) {
    if (object) ((com_release_fn)com_vtable(object)[2])(object);
}

static void hr_text(HRESULT hr, char *out, size_t cap) {
    snprintf(out, cap, "0x%08X", (unsigned)(uint32_t)hr);
}

static void configure_proxy(co_proxy_fn proxy, void *unknown) {
    if (!unknown || !proxy) return;
    (void)proxy(unknown, 0xFFFFFFFFu, 0xFFFFFFFFu, (void *)(intptr_t)-1, 6, 3, NULL, 0);
}

static void collect_wsl(wsl_info *out) {
    memset(out, 0, sizeof *out);
    snprintf(out->endpoint, sizeof out->endpoint, "WSLCSessionManager");

    HMODULE sdk = LoadLibraryExW(L"wslcsdk.dll", NULL, LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (sdk) {
        wslc_get_version_fn get_version = (wslc_get_version_fn)(void *)GetProcAddress(sdk, "WslcGetVersion");
        if (get_version) {
            wslc_version version = { 0, 0, 0 };
            if (SUCCEEDED(get_version(&version)))
                snprintf(out->version, sizeof out->version, "%u.%u.%u", (unsigned)version.Major, (unsigned)version.Minor,
                         (unsigned)version.Revision);
        }
        FreeLibrary(sdk);
    }

    HMODULE ole = LoadLibraryExW(L"ole32.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    co_init_fn co_init = ole ? (co_init_fn)(void *)GetProcAddress(ole, "CoInitializeEx") : NULL;
    co_uninit_fn co_uninit = ole ? (co_uninit_fn)(void *)GetProcAddress(ole, "CoUninitialize") : NULL;
    co_create_fn co_create = ole ? (co_create_fn)(void *)GetProcAddress(ole, "CoCreateInstance") : NULL;
    co_free_fn co_free = ole ? (co_free_fn)(void *)GetProcAddress(ole, "CoTaskMemFree") : NULL;
    co_proxy_fn co_proxy = ole ? (co_proxy_fn)(void *)GetProcAddress(ole, "CoSetProxyBlanket") : NULL;
    if (!co_init || !co_uninit || !co_create || !co_free) {
        char hr[16];
        hr_text((HRESULT)(0x80070000u | (GetLastError() & 0xFFFFu)), hr, sizeof hr);
        snprintf(out->error, sizeof out->error, "Failed to initialize COM for WSL Containers: %s", hr);
        return;
    }

    HRESULT init_hr = co_init(NULL, 0);
    int uninit_com = SUCCEEDED(init_hr);
    if (FAILED(init_hr) && init_hr != (HRESULT)0x80010106u) {
        char hr[16];
        hr_text(init_hr, hr, sizeof hr);
        snprintf(out->error, sizeof out->error, "Failed to initialize COM for WSL Containers: %s", hr);
        return;
    }

    void *manager = NULL;
    HRESULT hr = co_create(&CLSID_WSLCSessionManager, NULL, 0x4, &IID_IWSLCSessionManager, &manager);
    if (FAILED(hr)) {
        if (uninit_com) co_uninit();
        if (hr == (HRESULT)0x80040154u) {
            snprintf(out->error, sizeof out->error, "No local WSL container API found");
        } else {
            char text[16];
            hr_text(hr, text, sizeof text);
            snprintf(out->error, sizeof out->error, "Failed to open WSL container service: %s", text);
        }
        return;
    }

    configure_proxy(co_proxy, manager);
    if (out->version[0] == 0) {
        wslc_version version = { 0, 0, 0 };
        if (SUCCEEDED(((manager_get_version_fn)com_vtable(manager)[3])(manager, &version)))
            snprintf(out->version, sizeof out->version, "%u.%u.%u", (unsigned)version.Major, (unsigned)version.Minor,
                     (unsigned)version.Revision);
    }

    wslc_session_entry *sessions = NULL;
    uint32_t session_count = 0;
    hr = ((manager_list_sessions_fn)com_vtable(manager)[6])(manager, &sessions, &session_count);
    if (FAILED(hr)) {
        com_release(manager);
        if (uninit_com) co_uninit();
        char text[16];
        hr_text(hr, text, sizeof text);
        snprintf(out->error, sizeof out->error, "Failed to list WSL container sessions: %s", text);
        return;
    }

    out->available = 1;
    int has_error = 0;
    for (uint32_t i = 0; i < session_count; i++) {
        void *session = NULL;
        hr = ((manager_open_session_fn)com_vtable(manager)[7])(manager, sessions[i].SessionId, &session);
        if (FAILED(hr)) continue;
        configure_proxy(co_proxy, session);
        wslc_list_options options = { 1, -1, NULL, 0 };
        wslc_container_entry *containers = NULL;
        uint32_t container_count = 0;
        void *ports = NULL;
        uint32_t ports_count = 0;
        hr = ((session_list_containers_fn)com_vtable(session)[21])(session, &options, &containers, &container_count, &ports,
                                                                   &ports_count);
        if (SUCCEEDED(hr)) {
            out->total += container_count;
            for (uint32_t n = 0; n < container_count; n++)
                if (containers[n].State == 2) out->running++;
        } else if (!has_error) {
            char text[16];
            hr_text(hr, text, sizeof text);
            snprintf(out->error, sizeof out->error, "Failed to list WSL containers in session %u: %s",
                     (unsigned)sessions[i].SessionId, text);
            has_error = 1;
        }
        co_free(containers);
        co_free(ports);
        com_release(session);
    }

    co_free(sessions);
    com_release(manager);
    if (uninit_com) co_uninit();
    out->active = out->running > 0 ? 1 : 0;
}

void drac_container_wslc(char *version, size_t version_cap, char *endpoint, size_t endpoint_cap, char *error,
                         size_t error_cap, uint64_t *running, uint64_t *total, uint8_t *available, uint8_t *active) {
    wsl_info info;
    collect_wsl(&info);
    if (version_cap) snprintf(version, version_cap, "%s", info.version);
    if (endpoint_cap) snprintf(endpoint, endpoint_cap, "%s", info.endpoint);
    if (error_cap) snprintf(error, error_cap, "%s", info.error);
    *running = info.running;
    *total = info.total;
    *available = info.available;
    *active = info.active;
}
