/* MediaRemote access for now_playing, the macOS half of the C++ plugin (now_playing_macos.mm). The
 * framework is private and slow to load, so that happens at run time, on a thread of its own. */
#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { TEXT = 4096 }; /* Bytes for each text, as in now_playing.blood. */
enum { PLAYING = 0, NOTHING = 1, TIMED_OUT = 2, UNAVAILABLE = 3 };

/* Shared by whoever answers and whoever waits; the last to let go frees it. */
typedef struct {
    pthread_mutex_t mutex;
    pthread_cond_t answered;
    _Atomic int refs;
    int done;
    int status;
    const char *error;
    uint8_t present;
    char texts[3][TEXT];
} request;

static void release(request *r) {
    if (atomic_fetch_sub(&r->refs, 1) != 1) return;
    pthread_cond_destroy(&r->answered);
    pthread_mutex_destroy(&r->mutex);
    free(r);
}

static void answer(request *r, int status, const char *error) {
    pthread_mutex_lock(&r->mutex);
    r->status = status;
    r->error = error;
    r->done = 1;
    pthread_cond_signal(&r->answered);
    pthread_mutex_unlock(&r->mutex);
    release(r);
}

static void *ask(void *context) {
    request *r = context;
    void *remote = dlopen("/System/Library/PrivateFrameworks/MediaRemote.framework/MediaRemote", RTLD_LAZY);
    if (!remote) {
        answer(r, UNAVAILABLE, "Failed to load MediaRemote.framework");
        return NULL;
    }
    void (*get_info)(dispatch_queue_t, void (^)(CFDictionaryRef)) = dlsym(remote, "MRMediaRemoteGetNowPlayingInfo");
    /* CoreFoundation came with MediaRemote. */
    __typeof__(&CFDictionaryGetValue) get_value = dlsym(RTLD_DEFAULT, "CFDictionaryGetValue");
    __typeof__(&CFStringGetCString) get_text = dlsym(RTLD_DEFAULT, "CFStringGetCString");
    __typeof__(&__CFStringMakeConstantString) string = dlsym(RTLD_DEFAULT, "__CFStringMakeConstantString");
    if (!get_info || !get_value || !get_text || !string) {
        answer(r, UNAVAILABLE, "Failed to get MRMediaRemoteGetNowPlayingInfo function pointer");
        return NULL;
    }
    get_info(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^(CFDictionaryRef info) {
      CFStringRef keys[] = { string("kMRMediaRemoteNowPlayingInfoTitle"), string("kMRMediaRemoteNowPlayingInfoArtist"),
                             string("kMRMediaRemoteNowPlayingInfoAlbum") };
      for (int i = 0; info && i < 3; i++) {
          CFStringRef text = get_value(info, keys[i]);
          if (!text) continue;
          r->present |= (uint8_t)(1 << i);
          if (!get_text(text, r->texts[i], TEXT, kCFStringEncodingUTF8)) r->texts[i][0] = 0;
      }
      int playing = r->present & 1;
      answer(r, playing ? PLAYING : NOTHING, playing ? "" : "No media is currently playing");
    });
    return NULL;
}

uint64_t drac_now_playing_start(void) {
    request *r = calloc(1, sizeof *r);
    if (!r) return 0;
    pthread_mutex_init(&r->mutex, NULL);
    pthread_cond_init(&r->answered, NULL);
    atomic_init(&r->refs, 2);
    pthread_attr_t detached;
    pthread_attr_init(&detached);
    pthread_attr_setdetachstate(&detached, PTHREAD_CREATE_DETACHED);
    pthread_t thread;
    if (pthread_create(&thread, &detached, ask, r) != 0) ask(r);
    pthread_attr_destroy(&detached);
    return (uint64_t)(uintptr_t)r;
}

int32_t drac_now_playing(uint64_t handle, char *title, size_t title_cap, char *artist, size_t artist_cap, char *album,
                         size_t album_cap, uint8_t *present, char *err, size_t err_cap) {
    request *r = (request *)(uintptr_t)handle;
    if (!r) {
        snprintf(err, err_cap, "Out of memory");
        return UNAVAILABLE;
    }
    struct timespec deadline;
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_sec += 3;
    pthread_mutex_lock(&r->mutex);
    while (!r->done && pthread_cond_timedwait(&r->answered, &r->mutex, &deadline) != ETIMEDOUT) {}
    int status = r->done ? r->status : TIMED_OUT;
    if (r->done) {
        snprintf(title, title_cap, "%s", r->texts[0]);
        snprintf(artist, artist_cap, "%s", r->texts[1]);
        snprintf(album, album_cap, "%s", r->texts[2]);
        *present = r->present;
    }
    snprintf(err, err_cap, "%s", r->done ? r->error : "MediaRemote request timed out");
    pthread_mutex_unlock(&r->mutex);
    release(r);
    return status;
}
