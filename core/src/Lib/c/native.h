/* The readouts macOS and Windows take through C, in macos.c and windows.c; native.blood calls
 * them. Texts are written NUL-terminated and cut to fit. A function returns 0, or a text's length, on
 * success, and what drac_fail returned on failure. */
#pragma once

#include <stddef.h>
#include <stdint.h>

/* The numbers of DracErrorCode in c-api/include/draconis_c.h. */
enum {
    API_UNAVAILABLE = 0,
    CONFIGURATION_ERROR = 1,
    CORRUPTED_DATA = 2,
    INTERNAL_ERROR = 3,
    INVALID_ARGUMENT = 4,
    IO_ERROR = 5,
    NETWORK_ERROR = 6,
    NOT_FOUND = 7,
    PARSE_ERROR = 11,
    OUT_OF_MEMORY = 10,
    PERMISSION_DENIED = 12,
    PLATFORM_SPECIFIC = 14,
    RESOURCE_EXHAUSTED = 15,
    UNAVAILABLE_FEATURE = 17,
};

typedef struct {
    char name[1024];
    char mount[1024];
    char fstype[32];
    char drive_type[16];
    uint8_t is_system;
    uint64_t total;
    uint64_t used;
} drac_disk;

typedef struct {
    char name[64];
    char ipv4[16];
    char mac[18];
    /* Windows only: what the adapter is, and one of IFACE_*. */
    char description[256];
    uint8_t kind;
    uint8_t is_up;
    uint8_t is_loopback;
    uint32_t index;
} drac_iface;

enum { IFACE_OTHER = 0, IFACE_TUNNEL = 1, IFACE_PPP = 2 };

enum { BATTERY_UNKNOWN = 0, BATTERY_CHARGING = 1, BATTERY_DISCHARGING = 2, BATTERY_FULL = 3 };

typedef struct {
    int32_t status;
    uint8_t percentage;
    uint8_t has_percentage;
    uint8_t has_remaining;
    uint8_t pad;
    int64_t remaining_seconds;
} drac_battery;

typedef struct {
    uint64_t id;
    uint64_t width;
    uint64_t height;
    double refresh_hz;
    uint8_t is_primary;
} drac_display;

/* Keeps the message for drac_native_error; returns -(code + 1). */
int32_t drac_fail(int32_t code, const char *format, ...);
/* Copies a text; its length. */
int64_t drac_text(char *out, size_t cap, const char *text);

int64_t drac_native_error(char *out, size_t cap);
int32_t drac_native_os(char *name, size_t name_cap, char *version, size_t version_cap);
int64_t drac_native_kernel(char *out, size_t cap);
int64_t drac_native_host(char *out, size_t cap);
int64_t drac_native_cpu_model(char *out, size_t cap);
int64_t drac_native_gpu_model(char *out, size_t cap);
int32_t drac_native_cpu_cores(uint32_t *physical, uint32_t *logical);
int32_t drac_native_memory(uint64_t *used, uint64_t *total);
/* When the system started, in any unit: it only has to differ between boots. */
int32_t drac_native_boot_mark(int64_t *mark);
int32_t drac_native_uptime(int64_t *seconds);
int64_t drac_native_window_manager(char *out, size_t cap);
int64_t drac_native_desktop(char *out, size_t cap);
/* Windows only: the shell this program was started from, the user's name and the console's size. */
int64_t drac_native_shell(char *out, size_t cap);
int64_t drac_native_user(char *out, size_t cap);
int32_t drac_native_console_size(uint32_t *columns, uint32_t *rows);
int32_t drac_native_battery(drac_battery *out);
int32_t drac_native_disk_usage(uint64_t *used, uint64_t *total);
int32_t drac_native_system_disk(drac_disk *out);
int32_t drac_native_disk_by_path(const char *path, drac_disk *out);
int32_t drac_native_primary_iface(drac_iface *out);
int32_t drac_native_primary_display(drac_display *out);
/* These fill in at most `max` entries and set `count` to how many there are. */
int32_t drac_native_disks(drac_disk *out, size_t max, uint64_t *count);
int32_t drac_native_ifaces(drac_iface *out, size_t max, uint64_t *count);
/* Windows only: without addresses, which take the longest. */
int32_t drac_native_adapters(drac_iface *out, size_t max, uint64_t *count);
int32_t drac_native_has_ip(uint32_t index);
int32_t drac_native_displays(drac_display *out, size_t max, uint64_t *count);
