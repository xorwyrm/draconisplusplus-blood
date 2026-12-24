/* The macOS system calls the probes need, where the Darwin structures or frameworks make calling
 * them from Blood impractical. The messages are the C++ program's. */
#include "native.h"

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CGDirectDisplay.h>
#include <IOKit/ps/IOPSKeys.h>
#include <IOKit/ps/IOPowerSources.h>
#include <crt_externs.h>
#include <dlfcn.h>
#include <errno.h>
#include <ifaddrs.h>
#include <mach/mach_host.h>
#include <mach/mach_init.h>
#include <mach/vm_statistics.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <net/route.h>
#include <netdb.h>
#include <netinet/in.h>
#include <objc/message.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/sysctl.h>
#include <time.h>
#include <unistd.h>

/* Being linked to any framework costs every start 2 ms, so they are loaded when first used: below, these
 * names stand for the functions found that way. */
static void *framework_symbol(const char *framework, const char *name) {
    char path[128];
    snprintf(path, sizeof path, "/System/Library/Frameworks/%s.framework/%s", framework, framework);
    void *symbol = dlsym(dlopen(path, RTLD_LAZY), name);
    if (symbol == NULL) abort(); /* They are part of every macOS. */
    return symbol;
}

#define LAZY(framework, name) (*(__typeof__(&name))framework_symbol(framework, #name))
#define CFArrayGetCount LAZY("CoreFoundation", CFArrayGetCount)
#define CFArrayGetValueAtIndex LAZY("CoreFoundation", CFArrayGetValueAtIndex)
#define CFBooleanGetTypeID LAZY("CoreFoundation", CFBooleanGetTypeID)
#define CFBooleanGetValue LAZY("CoreFoundation", CFBooleanGetValue)
#define CFDictionaryGetValue LAZY("CoreFoundation", CFDictionaryGetValue)
#define CFGetTypeID LAZY("CoreFoundation", CFGetTypeID)
#define CFNumberGetTypeID LAZY("CoreFoundation", CFNumberGetTypeID)
#define CFNumberGetValue LAZY("CoreFoundation", CFNumberGetValue)
#define CFRelease LAZY("CoreFoundation", CFRelease)
#define CFStringCompare LAZY("CoreFoundation", CFStringCompare)
#define CGDisplayCopyDisplayMode LAZY("CoreGraphics", CGDisplayCopyDisplayMode)
#define CGDisplayModeGetRefreshRate LAZY("CoreGraphics", CGDisplayModeGetRefreshRate)
#define CGDisplayModeRelease LAZY("CoreGraphics", CGDisplayModeRelease)
#define CGDisplayPixelsHigh LAZY("CoreGraphics", CGDisplayPixelsHigh)
#define CGDisplayPixelsWide LAZY("CoreGraphics", CGDisplayPixelsWide)
#define CGGetOnlineDisplayList LAZY("CoreGraphics", CGGetOnlineDisplayList)
#define CGMainDisplayID LAZY("CoreGraphics", CGMainDisplayID)
#define IOPSCopyPowerSourcesInfo LAZY("IOKit", IOPSCopyPowerSourcesInfo)
#define IOPSCopyPowerSourcesList LAZY("IOKit", IOPSCopyPowerSourcesList)
#define IOPSGetPowerSourceDescription LAZY("IOKit", IOPSGetPowerSourceDescription)
#undef CFSTR
#define CFSTR(text) LAZY("CoreFoundation", __CFStringMakeConstantString)(text)

#if defined(__x86_64__)
/* On Intel Macs these names fill in the struct stat of macOS 10.4, but Blood's std reads today's. */
int std_fstat(int fd, struct stat *st) __asm("_fstat");
int std_lstat(const char *path, struct stat *st) __asm("_lstat");
int std_fstatat(int fd, const char *path, struct stat *st, int flags) __asm("_fstatat");
int std_fstat(int fd, struct stat *st) { return fstat(fd, st); }
int std_lstat(const char *path, struct stat *st) { return lstat(path, st); }
int std_fstatat(int fd, const char *path, struct stat *st, int flags) { return fstatat(fd, path, st, flags); }
#endif

static int64_t sysctl_text(const char *name, char *out, size_t cap) {
    char text[256] = { 0 };
    size_t length = sizeof text - 1;
    if (sysctlbyname(name, text, &length, NULL, 0) == -1) return drac_fail(RESOURCE_EXHAUSTED, "sysctlbyname('%s') failed: %s", name, strerror(errno));
    size_t end = strlen(text);
    while (end > 0 && text[end - 1] == ' ') text[--end] = 0; /* AMD pads its names. */
    return drac_text(out, cap, text);
}

int32_t drac_native_os(char *name, size_t name_cap, char *version, size_t version_cap) {
    char product[64] = { 0 };
    int64_t status = sysctl_text("kern.osproductversion", product, sizeof product);
    if (status < 0) return (int32_t)status;
    int major = 0, minor = 0;
    sscanf(product, "%d.%d", &major, &minor);
    const char *release = "Unknown";
    switch (major) {
        case 11: release = "Big Sur"; break;
        case 12: release = "Monterey"; break;
        case 13: release = "Ventura"; break;
        case 14: release = "Sonoma"; break;
        case 15: release = "Sequoia"; break;
        case 26: release = "Tahoe"; break;
        default: break;
    }
    drac_text(name, name_cap, "macOS");
    snprintf(version, version_cap, "%d.%d %s", major, minor, release);
    return 0;
}

/* Metal's default device, as in the C++ program's Bridge.mm. Metal only finds it once CoreGraphics is there. */
int64_t drac_native_gpu_model(char *out, size_t cap) {
    extern void *objc_autoreleasePoolPush(void);
    extern void objc_autoreleasePoolPop(void *);
    void *pool = objc_autoreleasePoolPush();
    (void)CGMainDisplayID();
    id device = ((id(*)(void))framework_symbol("Metal", "MTLCreateSystemDefaultDevice"))();
    id name = device ? ((id(*)(id, SEL))objc_msgSend)(device, sel_registerName("name")) : NULL;
    const char *text = name ? ((const char *(*)(id, SEL))objc_msgSend)(name, sel_registerName("UTF8String")) : NULL;
    int64_t length = text ? drac_text(out, cap, text)
                          : drac_fail(UNAVAILABLE_FEATURE, "macOS::GetGPUModel() failed: GPU model unavailable (no GPU present)");
    if (device) ((void (*)(id, SEL))objc_msgSend)(device, sel_registerName("release"));
    objc_autoreleasePoolPop(pool);
    return length;
}

int64_t drac_native_kernel(char *out, size_t cap) { return sysctl_text("kern.osrelease", out, cap); }
int64_t drac_native_host(char *out, size_t cap) { return sysctl_text("hw.model", out, cap); }
int64_t drac_native_cpu_model(char *out, size_t cap) { return sysctl_text("machdep.cpu.brand_string", out, cap); }

/* macOS always runs Aqua. */
int64_t drac_native_desktop(char *out, size_t cap) { return drac_text(out, cap, "Aqua"); }

int32_t drac_native_memory(uint64_t *used, uint64_t *total) {
    static mach_port_t host_port = 0;
    static vm_size_t page_size = 0;
    if (host_port == 0) host_port = mach_host_self();
    if (page_size == 0 && host_page_size(host_port, &page_size) != KERN_SUCCESS) {
        return drac_fail(RESOURCE_EXHAUSTED, "host_page_size failed to get page size (Mach API unavailable or resource exhausted)");
    }
    uint64_t total_mem = 0;
    size_t size = sizeof total_mem;
    if (sysctlbyname("hw.memsize", &total_mem, &size, NULL, 0) == -1) {
        return drac_fail(RESOURCE_EXHAUSTED, "sysctlbyname('hw.memsize') failed: %s", strerror(errno));
    }
    vm_statistics64_data_t vm_stats;
    memset(&vm_stats, 0, sizeof vm_stats);
    mach_msg_type_number_t info_count = (mach_msg_type_number_t)(sizeof vm_stats / sizeof(natural_t));
    if (host_statistics64(host_port, HOST_VM_INFO64, (host_info64_t)&vm_stats, &info_count) != KERN_SUCCESS) {
        return drac_fail(RESOURCE_EXHAUSTED, "host_statistics64 failed to get memory statistics (Mach API unavailable or resource exhausted)");
    }
    uint64_t active = vm_stats.active_count;
    uint64_t wire = vm_stats.wire_count;
    *used = (active + wire) * (uint64_t)page_size;
    *total = total_mem;
    return 0;
}

int32_t drac_native_boot_mark(int64_t *sec) {
    int mib[2] = { CTL_KERN, KERN_BOOTTIME };
    struct timeval boot;
    size_t len = sizeof boot;
    if (sysctl(mib, 2, &boot, &len, NULL, 0) == -1) {
        return drac_fail(RESOURCE_EXHAUSTED, "sysctl(CTL_KERN, KERN_BOOTTIME) failed: system boot time unavailable or resource exhausted");
    }
    *sec = (int64_t)boot.tv_sec;
    return 0;
}

int32_t drac_native_uptime(int64_t *seconds) {
    int64_t boot = 0;
    int32_t status = drac_native_boot_mark(&boot);
    if (status != 0) return status;
    int64_t now = (int64_t)time(NULL);
    *seconds = now > boot ? now - boot : 0;
    return 0;
}

int32_t drac_native_cpu_cores(uint32_t *physical, uint32_t *logical) {
    uint32_t p = 0, l = 0;
    size_t size = sizeof p;
    if (sysctlbyname("hw.physicalcpu", &p, &size, NULL, 0) == -1) {
        return drac_fail(RESOURCE_EXHAUSTED, "sysctlbyname('hw.physicalcpu') failed: %s", strerror(errno));
    }
    size = sizeof l;
    if (sysctlbyname("hw.logicalcpu", &l, &size, NULL, 0) == -1) {
        return drac_fail(RESOURCE_EXHAUSTED, "sysctlbyname('hw.logicalcpu') failed: %s", strerror(errno));
    }
    *physical = p;
    *logical = l;
    return 0;
}

int64_t drac_native_window_manager(char *out, size_t cap) {
    static const char *known[] = { "yabai", "chunkwm", "amethyst", "spectacle", "rectangle" };
    int mib[3] = { CTL_KERN, KERN_PROC, KERN_PROC_ALL };
    size_t len = 0;
    if (sysctl(mib, 3, NULL, &len, NULL, 0) == -1) {
        return drac_fail(RESOURCE_EXHAUSTED, "sysctl size query failed for KERN_PROC_ALL (process list unavailable or resource exhausted)");
    }
    if (len == 0) {
        return drac_fail(NOT_FOUND, "sysctl for KERN_PROC_ALL returned zero length (no processes found, feature not present)");
    }
    char *buf = malloc(len);
    if (buf == NULL) {
        return drac_fail(RESOURCE_EXHAUSTED, "sysctl data fetch failed for KERN_PROC_ALL (process list unavailable or resource exhausted)");
    }
    if (sysctl(mib, 3, buf, &len, NULL, 0) == -1) {
        free(buf);
        return drac_fail(RESOURCE_EXHAUSTED, "sysctl data fetch failed for KERN_PROC_ALL (process list unavailable or resource exhausted)");
    }
    if (len % sizeof(struct kinfo_proc) != 0) {
        free(buf);
        return drac_fail(CORRUPTED_DATA, "sysctl returned size %zu which is not a multiple of kinfo_proc size %zu (corrupt process list)", len, sizeof(struct kinfo_proc));
    }
    const struct kinfo_proc *procs = (const struct kinfo_proc *)buf;
    size_t count = len / sizeof(struct kinfo_proc);
    for (size_t i = 0; i < count; i++) {
        const char *name = procs[i].kp_proc.p_comm;
        size_t name_len = strlen(name);
        for (size_t j = 0; j < sizeof known / sizeof known[0]; j++) {
            size_t wm_len = strlen(known[j]);
            if (name_len == wm_len && strncasecmp(name, known[j], wm_len) == 0) {
                free(buf);
                return drac_text(out, cap, known[j]);
            }
        }
    }
    free(buf);
    return drac_text(out, cap, "Quartz");
}

int32_t drac_native_disk_usage(uint64_t *used, uint64_t *total) {
    struct statvfs st;
    if (statvfs("/", &st) == -1) {
        return drac_fail(IO_ERROR, "statvfs('/') failed: %s (errno %d)", strerror(errno), errno);
    }
    uint64_t block_size = (uint64_t)st.f_frsize;
    uint64_t total_bytes = (uint64_t)st.f_blocks * block_size;
    uint64_t free_bytes = (uint64_t)st.f_bfree * block_size;
    *used = total_bytes - free_bytes;
    *total = total_bytes;
    return 0;
}

static void fill_disk(const struct statfs *fs, int force_root_mount, drac_disk *out) {
    memset(out, 0, sizeof *out);
    snprintf(out->name, sizeof out->name, "%s", fs->f_mntfromname);
    snprintf(out->mount, sizeof out->mount, "%s", force_root_mount ? "/" : fs->f_mntonname);
    snprintf(out->fstype, sizeof out->fstype, "%s", fs->f_fstypename);
    strcpy(out->drive_type, (fs->f_flags & MNT_LOCAL) != 0 ? "Local" : "Network");
    out->is_system = force_root_mount || strcmp(fs->f_mntonname, "/") == 0 ? 1 : 0;
    uint64_t total_bytes = (uint64_t)fs->f_blocks * (uint64_t)fs->f_bsize;
    uint64_t free_bytes = (uint64_t)fs->f_bfree * (uint64_t)fs->f_bsize;
    out->total = total_bytes;
    out->used = total_bytes - free_bytes;
}

int32_t drac_native_disks(drac_disk *out, size_t max, uint64_t *count) {
    struct statfs *mounts = NULL;
    int mounted = getmntinfo(&mounts, MNT_NOWAIT);
    if (mounted == 0 || mounts == NULL) {
        return drac_fail(IO_ERROR, "getmntinfo() failed: could not enumerate mounted filesystems");
    }
    uint64_t kept = 0;
    for (int i = 0; i < mounted; i++) {
        const struct statfs *fs = &mounts[i];
        if ((fs->f_flags & MNT_LOCAL) == 0 && strcmp(fs->f_fstypename, "nfs") != 0) continue;
        uint64_t total_bytes = (uint64_t)fs->f_blocks * (uint64_t)fs->f_bsize;
        if (total_bytes == 0) continue;
        if (kept < max) fill_disk(fs, 0, &out[kept]);
        kept++;
    }
    *count = kept;
    return 0;
}

static int32_t disk_at(const char *path, int force_root_mount, drac_disk *out) {
    struct statfs fs;
    if (statfs(path, &fs) == -1) return drac_fail(IO_ERROR, "statfs('%s') failed: %s (errno %d)", path, strerror(errno), errno);
    fill_disk(&fs, force_root_mount, out);
    return 0;
}

int32_t drac_native_system_disk(drac_disk *out) { return disk_at("/", 1, out); }
int32_t drac_native_disk_by_path(const char *path, drac_disk *out) { return disk_at(path, 0, out); }

static void fill_iface_addr(drac_iface *iface, const struct ifaddrs *ifa) {
    if (ifa->ifa_addr == NULL) return;
    iface->is_up = (ifa->ifa_flags & IFF_UP) != 0 ? 1 : 0;
    iface->is_loopback = (ifa->ifa_flags & IFF_LOOPBACK) != 0 ? 1 : 0;
    if (ifa->ifa_addr->sa_family == AF_INET) {
        char host[NI_MAXHOST];
        if (getnameinfo(ifa->ifa_addr, sizeof(struct sockaddr_in), host, sizeof host, NULL, 0, NI_NUMERICHOST) == 0) {
            snprintf(iface->ipv4, sizeof iface->ipv4, "%s", host);
        }
    } else if (ifa->ifa_addr->sa_family == AF_LINK) {
        const struct sockaddr_dl *sdl = (const struct sockaddr_dl *)ifa->ifa_addr;
        if (sdl != NULL && sdl->sdl_alen == 6) {
            const unsigned char *mac = (const unsigned char *)LLADDR(sdl);
            snprintf(iface->mac, sizeof iface->mac, "%02x:%02x:%02x:%02x:%02x:%02x",
                     mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
        }
    }
}

static int compare_iface_names(const void *a, const void *b) {
    return strcmp(((const drac_iface *)a)->name, ((const drac_iface *)b)->name);
}

int32_t drac_native_ifaces(drac_iface *out, size_t max, uint64_t *count) {
    struct ifaddrs *list = NULL;
    if (getifaddrs(&list) == -1) {
        return drac_fail(RESOURCE_EXHAUSTED, "getifaddrs() failed: %s (resource exhausted or API unavailable)", strerror(errno));
    }
    size_t cap = 0;
    for (const struct ifaddrs *ifa = list; ifa != NULL; ifa = ifa->ifa_next) cap++;
    drac_iface *tmp = cap > 0 ? calloc(cap, sizeof *tmp) : NULL;
    if (cap > 0 && tmp == NULL) {
        freeifaddrs(list);
        return drac_fail(RESOURCE_EXHAUSTED, "getifaddrs() failed: %s (resource exhausted or API unavailable)", strerror(errno));
    }
    size_t n = 0;
    for (const struct ifaddrs *ifa = list; ifa != NULL; ifa = ifa->ifa_next) {
        if (ifa->ifa_addr == NULL || ifa->ifa_name == NULL) continue;
        size_t idx = n;
        for (size_t i = 0; i < n; i++) {
            if (strcmp(tmp[i].name, ifa->ifa_name) == 0) {
                idx = i;
                break;
            }
        }
        if (idx == n) {
            snprintf(tmp[n].name, sizeof tmp[n].name, "%s", ifa->ifa_name);
            n++;
        }
        fill_iface_addr(&tmp[idx], ifa);
    }
    freeifaddrs(list);
    if (n == 0) {
        free(tmp);
        return drac_fail(UNAVAILABLE_FEATURE, "No network interfaces found (getifaddrs returned empty list, feature not present)");
    }
    qsort(tmp, n, sizeof *tmp, compare_iface_names);
    size_t copy = n < max ? n : max;
    if (copy > 0) memcpy(out, tmp, copy * sizeof *tmp);
    *count = n;
    free(tmp);
    return 0;
}

int32_t drac_native_primary_iface(drac_iface *out) {
    int mib[6] = { CTL_NET, PF_ROUTE, 0, AF_INET, NET_RT_FLAGS, RTF_GATEWAY };
    size_t len = 0;
    if (sysctl(mib, 6, NULL, &len, NULL, 0) == -1) {
        return drac_fail(RESOURCE_EXHAUSTED, "sysctl(CTL_NET, PF_ROUTE, ...) failed to get routing table size (network API unavailable or resource exhausted)");
    }
    char stack_buf[4096];
    char *buf = stack_buf;
    char *dyn_buf = NULL;
    if (len > sizeof stack_buf) {
        dyn_buf = malloc(len);
        if (dyn_buf == NULL) {
            return drac_fail(RESOURCE_EXHAUSTED, "sysctl(CTL_NET, PF_ROUTE, ...) failed to get routing table dump (network API unavailable or resource exhausted)");
        }
        buf = dyn_buf;
    }
    if (sysctl(mib, 6, buf, &len, NULL, 0) == -1) {
        free(dyn_buf);
        return drac_fail(RESOURCE_EXHAUSTED, "sysctl(CTL_NET, PF_ROUTE, ...) failed to get routing table dump (network API unavailable or resource exhausted)");
    }
    uint32_t primary_index = 0;
    for (size_t offset = 0; offset + sizeof(struct rt_msghdr) <= len;) {
        const struct rt_msghdr *rtm = (const struct rt_msghdr *)(buf + offset);
        if (rtm->rtm_msglen == 0) break;
        if (rtm->rtm_msglen < sizeof(struct rt_msghdr) || offset + rtm->rtm_msglen > len) break;
        const struct sockaddr *saddr = (const struct sockaddr *)(rtm + 1);
        if ((size_t)((const char *)saddr - buf) + sizeof(struct sockaddr) <= offset + rtm->rtm_msglen &&
            saddr->sa_family == AF_INET && (rtm->rtm_addrs & RTA_DST) != 0 &&
            ((const struct sockaddr_in *)saddr)->sin_addr.s_addr == 0) {
            primary_index = rtm->rtm_index;
            break;
        }
        offset += rtm->rtm_msglen;
    }
    free(dyn_buf);
    if (primary_index == 0) {
        return drac_fail(UNAVAILABLE_FEATURE, "Could not determine primary interface index from routing table (no default route found, feature not present)");
    }
    struct ifaddrs *list = NULL;
    if (getifaddrs(&list) == -1) {
        return drac_fail(RESOURCE_EXHAUSTED, "getifaddrs() failed: %s (resource exhausted or API unavailable)", strerror(errno));
    }
    memset(out, 0, sizeof *out);
    int found = 0;
    for (const struct ifaddrs *ifa = list; ifa != NULL; ifa = ifa->ifa_next) {
        if (ifa->ifa_addr == NULL || ifa->ifa_name == NULL) continue;
        if (if_nametoindex(ifa->ifa_name) != primary_index) continue;
        found = 1;
        snprintf(out->name, sizeof out->name, "%s", ifa->ifa_name);
        fill_iface_addr(out, ifa);
    }
    freeifaddrs(list);
    if (!found) {
        return drac_fail(UNAVAILABLE_FEATURE, "Found primary interface index '%u' but could not find its details via getifaddrs (feature not present)", (unsigned)primary_index);
    }
    return 0;
}

static int cf_number_i64(CFDictionaryRef dict, CFStringRef key, int64_t *out) {
    const CFNumberRef value = (const CFNumberRef)CFDictionaryGetValue(dict, key);
    if (value == NULL) return 0;
    int64_t result = 0;
    if (CFNumberGetValue(value, kCFNumberSInt64Type, &result)) {
        *out = result;
        return 1;
    }
    return 0;
}

int32_t drac_native_battery(drac_battery *out) {
    CFTypeRef info = IOPSCopyPowerSourcesInfo();
    if (info == NULL) {
        return drac_fail(UNAVAILABLE_FEATURE, "IOPSCopyPowerSourcesInfo() returned nullptr (IOKit unavailable or no power sources/feature not present)");
    }
    CFArrayRef list = IOPSCopyPowerSourcesList(info);
    if (list == NULL) {
        CFRelease(info);
        return drac_fail(API_UNAVAILABLE, "IOPSCopyPowerSourcesList() returned nullptr");
    }
    CFIndex count = CFArrayGetCount(list);
    for (CFIndex i = 0; i < count; i++) {
        CFDictionaryRef desc = IOPSGetPowerSourceDescription(info, CFArrayGetValueAtIndex(list, i));
        if (desc == NULL) continue;
        const CFStringRef type = (const CFStringRef)CFDictionaryGetValue(desc, CFSTR(kIOPSTypeKey));
        if (type == NULL || CFStringCompare(type, CFSTR(kIOPSInternalBatteryType), 0) != kCFCompareEqualTo) continue;
        int64_t pct = 0;
        if (cf_number_i64(desc, CFSTR(kIOPSCurrentCapacityKey), &pct)) {
            if (pct < 0 || pct > 255) pct = 0;
        } else {
            pct = 0;
        }
        int charging = 0;
        CFTypeRef charging_ref = CFDictionaryGetValue(desc, CFSTR(kIOPSIsChargingKey));
        if (charging_ref != NULL) {
            if (CFGetTypeID(charging_ref) == CFBooleanGetTypeID()) {
                charging = CFBooleanGetValue((CFBooleanRef)charging_ref) ? 1 : 0;
            } else if (CFGetTypeID(charging_ref) == CFNumberGetTypeID()) {
                int32_t value = 0;
                if (CFNumberGetValue((CFNumberRef)charging_ref, kCFNumberIntType, &value)) charging = value != 0 ? 1 : 0;
            }
        }
        int32_t status = charging ? (pct == 100 ? BATTERY_FULL : BATTERY_CHARGING) : BATTERY_DISCHARGING;
        int64_t minutes = 0;
        int has_remaining = 0;
        if (cf_number_i64(desc, CFSTR(kIOPSTimeToEmptyKey), &minutes) && minutes > 0 && minutes <= 2147483647) {
            has_remaining = 1;
            out->remaining_seconds = minutes * 60;
        }
        out->status = status;
        out->percentage = (uint8_t)pct;
        out->has_percentage = 1;
        out->has_remaining = (uint8_t)has_remaining;
        CFRelease(list);
        CFRelease(info);
        return 0;
    }
    CFRelease(list);
    CFRelease(info);
    return drac_fail(UNAVAILABLE_FEATURE, "No internal battery found (no IOPSInternalBatteryType in power sources, feature not present)");
}

int32_t drac_native_primary_display(drac_display *out) {
    CGDirectDisplayID id = CGMainDisplayID();
    size_t width = CGDisplayPixelsWide(id);
    size_t height = CGDisplayPixelsHigh(id);
    if (width == 0 || height == 0) {
        return drac_fail(UNAVAILABLE_FEATURE, "CGDisplayPixelsWide/High returned 0 for displayID %u (no display or API unavailable)", (unsigned)id);
    }
    CGDisplayModeRef mode = CGDisplayCopyDisplayMode(id);
    if (mode == NULL) {
        return drac_fail(UNAVAILABLE_FEATURE, "CGDisplayCopyDisplayMode failed for displayID %u (no display mode available)", (unsigned)id);
    }
    double rate = CGDisplayModeGetRefreshRate(mode);
    CGDisplayModeRelease(mode);
    memset(out, 0, sizeof *out);
    out->id = (uint64_t)id;
    out->width = (uint64_t)width;
    out->height = (uint64_t)height;
    out->refresh_hz = (double)(uint16_t)rate;
    out->is_primary = id == CGMainDisplayID() ? 1 : 0;
    return 0;
}

int32_t drac_native_displays(drac_display *out, size_t max, uint64_t *count) {
    uint32_t display_count = 0;
    if (CGGetOnlineDisplayList(0, NULL, &display_count) != kCGErrorSuccess) {
        return drac_fail(UNAVAILABLE_FEATURE, "CGGetOnlineDisplayList failed to get display count (CoreGraphics API unavailable or no displays)");
    }
    if (display_count == 0) {
        return drac_fail(UNAVAILABLE_FEATURE, "No displays found (displayCount == 0, feature not present)");
    }
    CGDirectDisplayID stack_ids[16];
    CGDirectDisplayID *ids = stack_ids;
    CGDirectDisplayID *dyn_ids = NULL;
    if (display_count > 16) {
        dyn_ids = malloc((size_t)display_count * sizeof *dyn_ids);
        if (dyn_ids == NULL) {
            return drac_fail(UNAVAILABLE_FEATURE, "CGGetOnlineDisplayList failed to get display list (CoreGraphics API unavailable or no displays)");
        }
        ids = dyn_ids;
    }
    if (CGGetOnlineDisplayList(display_count, ids, &display_count) != kCGErrorSuccess) {
        free(dyn_ids);
        return drac_fail(UNAVAILABLE_FEATURE, "CGGetOnlineDisplayList failed to get display list (CoreGraphics API unavailable or no displays)");
    }
    CGDirectDisplayID main_id = CGMainDisplayID();
    uint64_t kept = 0;
    for (uint32_t i = 0; i < display_count; i++) {
        CGDirectDisplayID id = ids[i];
        size_t width = CGDisplayPixelsWide(id);
        size_t height = CGDisplayPixelsHigh(id);
        if (width == 0 || height == 0) continue;
        int primary = id == main_id ? 1 : 0;
        double rate = 0.0;
        if (primary) {
            CGDisplayModeRef mode = CGDisplayCopyDisplayMode(id);
            if (mode != NULL) {
                rate = CGDisplayModeGetRefreshRate(mode);
                CGDisplayModeRelease(mode);
            }
        }
        if (kept < max) {
            memset(&out[kept], 0, sizeof out[kept]);
            out[kept].id = (uint64_t)id;
            out[kept].width = (uint64_t)width;
            out[kept].height = (uint64_t)height;
            out[kept].refresh_hz = rate;
            out[kept].is_primary = (uint8_t)primary;
        }
        kept++;
    }
    free(dyn_ids);
    *count = kept;
    return 0;
}

int32_t drac_become(const char *path) {
    int argc = *_NSGetArgc();
    char **argv = *_NSGetArgv();
    if (argc < 0) argc = 0;
    char **args = calloc((size_t)argc + 2, sizeof *args);
    if (args == NULL) return ENOMEM;
    args[0] = (char *)path;
    for (int i = 1; i < argc; i++) args[i] = argv[i];
    args[argc] = NULL;
    execv(path, args);
    int code = errno;
    dprintf(2, "draconis-blood: can't start %s, which belongs beside this program: %s\n", path, strerror(code));
    free(args);
    return code;
}
