/* The current media session, the Windows half of the C++ plugin (now_playing.cpp). NPSM, which the
 * system's own media controls use, is undocumented: its interfaces are called by their position. */
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#define INITGUID
#include <windows.h>

#include <objbase.h>
#include <propsys.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

DEFINE_GUID(CLSID_NowPlayingSessionManager, 0xBCBB9860, 0xC012, 0x4AD7, 0xA9, 0x38, 0x6E, 0x33, 0x7A, 0xE6, 0xAB, 0xA5);
DEFINE_GUID(IID_INowPlayingSessionManager, 0x3B6A7908, 0xCE07, 0x4BA9, 0x87, 0x8C, 0x6E, 0x4A, 0x15, 0xDB, 0x5E, 0x5B);
DEFINE_GUID(IID_INowPlayingSession, 0x431268CF, 0x7477, 0x4285, 0x95, 0x0B, 0x6F, 0x89, 0x2A, 0x94, 0x47, 0x12);
DEFINE_GUID(IID_IMediaPlaybackDataSource, 0x0F4521BE, 0xA0B8, 0x4116, 0xB3, 0xB1, 0xBF, 0xEC, 0xEB, 0xAE, 0xEB, 0xE6);
DEFINE_GUID(IID_IMediaPlaybackDataSource2, 0xC4F66B80, 0xDF04, 0x4F79, 0xAF, 0xC2, 0xBE, 0xE3, 0xFC, 0x7C, 0x46, 0xE3);
static const PROPERTYKEY TITLE = { { 0xF29F85E0, 0x4FF9, 0x1068, { 0xAB, 0x91, 0x08, 0x00, 0x2B, 0x27, 0xB3, 0xD9 } }, 2 };
static const PROPERTYKEY ARTIST = { { 0x56A3372E, 0xCE9C, 0x11D2, { 0x9F, 0x0E, 0x00, 0x60, 0x97, 0xC6, 0x86, 0xF6 } }, 2 };
static const PROPERTYKEY ALBUM = { { 0x56A3372E, 0xCE9C, 0x11D2, { 0x9F, 0x0E, 0x00, 0x60, 0x97, 0xC6, 0x86, 0xF6 } }, 4 };

/* Positions of the methods used, all of which write one pointer or number. */
enum { MANAGER_COUNT = 3, MANAGER_CURRENT_SESSION = 4, SESSION_ACTIVATE_DATA_SOURCE = 11, DATA_SOURCE_MEDIA_OBJECT_INFO = 5 };

static HRESULT call(IUnknown *object, int method, void *out) {
    typedef HRESULT(STDMETHODCALLTYPE * getter)(IUnknown *, void *);
    return (*(getter **)object)[method](object, out);
}

static void release(void *object) {
    if (object) IUnknown_Release((IUnknown *)object);
}

typedef HRESULT(STDAPICALLTYPE *clear_fn)(PROPVARIANT *);

/* Whether `key` has a text, which goes to `out`. */
static int read_text(IPropertyStore *store, const PROPERTYKEY *key, clear_fn clear, char *out, size_t cap) {
    PROPVARIANT value = { 0 };
    int written = 0;
    if (SUCCEEDED(IPropertyStore_GetValue(store, key, &value)) && value.vt == VT_LPWSTR && value.pwszVal && value.pwszVal[0]) {
        written = WideCharToMultiByte(CP_UTF8, 0, value.pwszVal, -1, out, (int)cap, NULL, NULL);
        if (written == 0) out[0] = 0; /* Longer than anything that could be shown. */
    }
    clear(&value);
    return written > 0;
}

enum { TEXT = 4096 }; /* Bytes for each text, as in now_playing.blood. */

typedef struct {
    HANDLE thread;
    int32_t status;
    uint8_t present;
    char texts[3][TEXT];
    char error[256];
} request;

/* Answers a request: 0, or 1 when nothing plays and 3 when Windows can't tell, with the reason. */
static int32_t ask(request *r) {
    char *err = r->error;
    size_t err_cap = sizeof r->error;
    /* What ole32.dll passes these on to, without the rest of it. */
    HMODULE com = LoadLibraryExW(L"combase.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    __typeof__(&CoInitializeEx) initialize = com ? (__typeof__(&CoInitializeEx))(void *)GetProcAddress(com, "CoInitializeEx") : NULL;
    __typeof__(&CoUninitialize) uninitialize = com ? (__typeof__(&CoUninitialize))(void *)GetProcAddress(com, "CoUninitialize") : NULL;
    __typeof__(&CoCreateInstance) create = com ? (__typeof__(&CoCreateInstance))(void *)GetProcAddress(com, "CoCreateInstance") : NULL;
    clear_fn clear = com ? (clear_fn)(void *)GetProcAddress(com, "PropVariantClear") : NULL;
    if (!initialize || !uninitialize || !create || !clear) {
        snprintf(err, err_cap, "combase.dll is unavailable");
        return 3;
    }

    int initialized = SUCCEEDED(initialize(NULL, COINIT_MULTITHREADED));
    IUnknown *manager = NULL, *any_session = NULL, *session = NULL, *any_source = NULL, *source = NULL;
    IPropertyStore *store = NULL;
    ULONG64 count = 0;
    int32_t status = 3;
    HRESULT result = create(&CLSID_NowPlayingSessionManager, NULL, CLSCTX_ALL, &IID_INowPlayingSessionManager, (void **)&manager);
    if (FAILED(result)) {
        snprintf(err, err_cap, "Failed to create NowPlayingSessionManager (HRESULT: 0x%08lX)", result);
        goto done;
    }
    call(manager, MANAGER_COUNT, &count);
    result = call(manager, MANAGER_CURRENT_SESSION, &any_session);
    if (FAILED(result) || !any_session) {
        snprintf(err, err_cap, "No media session found (HRESULT: 0x%08lX, sessionCount=%llu)", result, count);
        status = 1;
        goto done;
    }
    result = IUnknown_QueryInterface(any_session, &IID_INowPlayingSession, (void **)&session);
    if (FAILED(result)) {
        snprintf(err, err_cap, "Failed to get INowPlayingSession interface (HRESULT: 0x%08lX)", result);
        goto done;
    }
    result = call(session, SESSION_ACTIVATE_DATA_SOURCE, &any_source);
    if (FAILED(result) || !any_source) {
        snprintf(err, err_cap, "Failed to activate MediaPlaybackDataSource (HRESULT: 0x%08lX)", result);
        goto done;
    }
    result = IUnknown_QueryInterface(any_source, &IID_IMediaPlaybackDataSource2, (void **)&source);
    if (FAILED(result)) result = IUnknown_QueryInterface(any_source, &IID_IMediaPlaybackDataSource, (void **)&source);
    if (FAILED(result)) {
        snprintf(err, err_cap, "Failed to get IMediaPlaybackDataSource interface (HRESULT: 0x%08lX)", result);
        goto done;
    }
    result = call(source, DATA_SOURCE_MEDIA_OBJECT_INFO, &store);
    if (FAILED(result) || !store) {
        snprintf(err, err_cap, "Failed to get media object info");
        goto done;
    }
    r->present = (uint8_t)(read_text(store, &TITLE, clear, r->texts[0], TEXT) | read_text(store, &ARTIST, clear, r->texts[1], TEXT) << 1 |
                           read_text(store, &ALBUM, clear, r->texts[2], TEXT) << 2);
    status = 0;
done:
    release(store);
    release(source);
    release(any_source);
    release(session);
    release(any_session);
    release(manager);
    if (initialized) uninitialize();
    return status;
}

static DWORD WINAPI ask_thread(void *context) {
    request *r = context;
    r->status = ask(r);
    return 0;
}

/* On a thread, because loading COM and asking the service for its sessions takes a while. */
uint64_t drac_now_playing_start(void) {
    request *r = calloc(1, sizeof *r);
    if (!r) return 0;
    r->thread = CreateThread(NULL, 0, ask_thread, r, 0, NULL);
    if (!r->thread) ask_thread(r);
    return (uint64_t)(uintptr_t)r;
}

int32_t drac_now_playing(uint64_t handle, char *title, size_t title_cap, char *artist, size_t artist_cap, char *album,
                         size_t album_cap, uint8_t *present, char *err, size_t err_cap) {
    request *r = (request *)(uintptr_t)handle;
    if (!r) {
        snprintf(err, err_cap, "Out of memory");
        return 3;
    }
    if (r->thread && WaitForSingleObject(r->thread, 3000) != WAIT_OBJECT_0) {
        /* The thread still uses the request, so it's never freed. */
        snprintf(err, err_cap, "The media session request timed out");
        return 2;
    }
    snprintf(title, title_cap, "%s", r->texts[0]);
    snprintf(artist, artist_cap, "%s", r->texts[1]);
    snprintf(album, album_cap, "%s", r->texts[2]);
    snprintf(err, err_cap, "%s", r->error);
    *present = r->present;
    int32_t status = r->status;
    if (r->thread) CloseHandle(r->thread);
    free(r);
    return status;
}
