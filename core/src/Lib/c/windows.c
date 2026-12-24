/* The Windows readouts, after the C++ program's OS/Windows.cpp. dxgi, iphlpapi and user32 are
 * loaded when first used, so that a run only pays for what it shows. */
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#define INITGUID
#include <winsock2.h>
#include <ws2ipdef.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <dxgi.h>
#include <intrin.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "native.h"

/* How often to ask again for a list that outgrew its buffer. */
enum { ATTEMPTS = 4 };

/* A function of a system library, or NULL. */
#define LOAD(library, function) ((__typeof__(&function))(void *)load(library, #function))

static FARPROC load(const wchar_t *library, const char *function) {
    HMODULE module = LoadLibraryExW(library, NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return module ? GetProcAddress(module, function) : NULL;
}

static int64_t wide_text(char *out, size_t cap, const wchar_t *text, int length) {
    if (cap == 0) return 0;
    int size = WideCharToMultiByte(CP_UTF8, 0, text, length, NULL, 0, NULL, NULL);
    char *utf8 = malloc((size_t)size + 1);
    if (!utf8) return drac_fail(OUT_OF_MEMORY, "Out of memory");
    WideCharToMultiByte(CP_UTF8, 0, text, length, utf8, size, NULL, NULL);
    utf8[size] = 0;
    int64_t written = drac_text(out, cap, utf8);
    free(utf8);
    return written;
}

static int64_t registry_text(HKEY key, const wchar_t *name, wchar_t *text, DWORD room) {
    DWORD type = 0, size = (room - 1) * sizeof *text;
    LSTATUS status = RegQueryValueExW(key, name, NULL, &type, (BYTE *)text, &size);
    if (status == ERROR_FILE_NOT_FOUND) return drac_fail(NOT_FOUND, "Registry value not found");
    if (status == ERROR_ACCESS_DENIED) return drac_fail(PERMISSION_DENIED, "Permission denied while reading registry value");
    if (status != ERROR_SUCCESS) return drac_fail(PLATFORM_SPECIFIC, "RegQueryValueExW failed with error code: %ld", status);
    if (type != REG_SZ && type != REG_EXPAND_SZ) return drac_fail(PARSE_ERROR, "Registry value exists but is not a string type. Type is: %lu", type);
    text[size / sizeof *text] = 0;
    return 0;
}

/* KUSER_SHARED_DATA, mapped at this address in every process. Unlike GetVersionEx it's never wrong. */
static DWORD version_part(ULONG_PTR offset) { return *(const volatile DWORD *)(0x7FFE0000 + offset); }
static DWORD build_number(void) { return version_part(0x260); }

int32_t drac_native_os(char *name, size_t name_cap, char *version, size_t version_cap) {
    HKEY key;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", 0, KEY_READ, &key) != ERROR_SUCCESS)
        return drac_fail(NOT_FOUND, "Failed to open registry key");
    wchar_t product[256], display[256];
    int64_t status = registry_text(key, L"ProductName", product, ARRAYSIZE(product));
    /* Windows 10 before 20H2 has only the second, and some have neither. */
    if (status == 0 && registry_text(key, L"DisplayVersion", display, ARRAYSIZE(display)) != 0 &&
        registry_text(key, L"ReleaseId", display, ARRAYSIZE(display)) != 0)
        display[0] = 0;
    RegCloseKey(key);
    if (status != 0) return (int32_t)status;
    if (!product[0]) return drac_fail(NOT_FOUND, "ProductName not found in registry");
    /* Windows 11 still calls itself Windows 10 here. */
    wchar_t *ten = build_number() >= 22000 ? wcsstr(product, L"Windows 10") : NULL;
    if (ten && (ten == product || !iswalnum(ten[-1])) && !iswalnum(ten[10])) ten[9] = L'1';
    wide_text(name, name_cap, product, -1);
    wide_text(version, version_cap, display, -1);
    return 0;
}

int64_t drac_native_kernel(char *out, size_t cap) {
    char text[64];
    snprintf(text, sizeof text, "%lu.%lu.%lu", version_part(0x26C), version_part(0x270), build_number());
    return drac_text(out, cap, text);
}

int64_t drac_native_desktop(char *out, size_t cap) {
    DWORD build = build_number();
    return drac_text(out, cap, build >= 15063 ? "Fluent" : build >= 9200 ? "Metro" : build >= 6000 ? "Aero" : "Classic");
}

int64_t drac_native_host(char *out, size_t cap) {
    HKEY key;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\BIOS", 0, KEY_READ, &key) != ERROR_SUCCESS)
        return drac_fail(NOT_FOUND, "Failed to open BIOS registry key");
    wchar_t text[1024];
    int64_t status = registry_text(key, L"SystemFamily", text, ARRAYSIZE(text));
    if (status != 0 || !text[0]) status = registry_text(key, L"SystemProductName", text, ARRAYSIZE(text));
    RegCloseKey(key);
    if (status != 0 || !text[0]) return drac_fail(NOT_FOUND, "Failed to get system family or product name from BIOS registry");
    return wide_text(out, cap, text, -1);
}

int64_t drac_native_cpu_model(char *out, size_t cap) {
#if defined(_M_X64) || defined(_M_IX86)
    int registers[4];
    __cpuid(registers, 0x80000000);
    if ((unsigned)registers[0] >= 0x80000004) {
        char brand[49] = { 0 };
        for (int i = 0; i < 3; i++) {
            __cpuid(registers, (int)0x80000002 + i);
            memcpy(brand + i * 16, registers, sizeof registers);
        }
        size_t length = strlen(brand);
        while (length > 0 && (brand[length - 1] == ' ' || (brand[length - 1] >= '\t' && brand[length - 1] <= '\r'))) brand[--length] = 0;
        if (length > 0) return drac_text(out, cap, brand);
    }
#endif
    HKEY key;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0, KEY_READ, &key) == ERROR_SUCCESS) {
        wchar_t text[256];
        int64_t status = registry_text(key, L"ProcessorNameString", text, ARRAYSIZE(text));
        RegCloseKey(key);
        if (status == 0) return wide_text(out, cap, text, -1);
    }
    return drac_fail(NOT_FOUND, "All methods to get CPU model failed on this platform");
}

/* The name of the only graphics card Windows has ever set up, or -1 if there are several or none. */
static int64_t only_gpu(char *out, size_t cap) {
    HKEY cards;
    const wchar_t *path = L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}";
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, path, 0, KEY_READ, &cards) != ERROR_SUCCESS) return -1;
    int found = 0;
    wchar_t card[256], name[256], other[256];
    for (DWORD i = 0; found < 2; i++) {
        DWORD length = 256, size = sizeof name;
        if (RegEnumKeyExW(cards, i, card, &length, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
        if (RegGetValueW(cards, card, L"DriverDesc", RRF_RT_REG_SZ, NULL, found ? other : name, &size) == ERROR_SUCCESS) found++;
    }
    RegCloseKey(cards);
    return found == 1 && name[0] ? wide_text(out, cap, name, -1) : -1;
}

/* DXGI knows which card comes first, but takes far longer to load than the registry. */
int64_t drac_native_gpu_model(char *out, size_t cap) {
    int64_t length = only_gpu(out, cap);
    if (length > 0) return length;
    IDXGIFactory *factory;
    __typeof__(&CreateDXGIFactory) create = LOAD(L"dxgi.dll", CreateDXGIFactory);
    if (!create) return drac_fail(API_UNAVAILABLE, "dxgi.dll is unavailable");
    HRESULT result = create(&IID_IDXGIFactory, (void **)&factory);
    if (FAILED(result)) return drac_fail(API_UNAVAILABLE, "Failed to create DXGI factory: %ld", result);
    IDXGIAdapter *adapter;
    result = IDXGIFactory_EnumAdapters(factory, 0, &adapter);
    IDXGIFactory_Release(factory);
    if (result == DXGI_ERROR_NOT_FOUND) return drac_fail(NOT_FOUND, "No GPU adapter found");
    if (FAILED(result)) return drac_fail(API_UNAVAILABLE, "Failed to enumerate adapters");
    DXGI_ADAPTER_DESC about;
    result = IDXGIAdapter_GetDesc(adapter, &about);
    IDXGIAdapter_Release(adapter);
    if (FAILED(result)) return drac_fail(API_UNAVAILABLE, "Failed to get adapter description");
    return wide_text(out, cap, about.Description, -1);
}

int32_t drac_native_cpu_cores(uint32_t *physical, uint32_t *logical) {
    *logical = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    if (*logical == 0) return drac_fail(API_UNAVAILABLE, "GetActiveProcessorCount failed with error code %lu", GetLastError());
    BYTE *cores = NULL;
    DWORD size = 0;
    int attempt = 0;
    while (!GetLogicalProcessorInformationEx(RelationProcessorCore, (SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX *)cores, &size)) {
        DWORD error = GetLastError();
        free(cores);
        if (error != ERROR_INSUFFICIENT_BUFFER || attempt++ == ATTEMPTS) return drac_fail(API_UNAVAILABLE, "GetLogicalProcessorInformationEx failed: %lu", error);
        cores = malloc(size);
        if (!cores) return drac_fail(OUT_OF_MEMORY, "Out of memory");
    }
    *physical = 0;
    for (DWORD at = 0; at < size; (*physical)++) {
        DWORD length = ((SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX *)(cores + at))->Size;
        if (length == 0) break;
        at += length;
    }
    free(cores);
    return *physical > 0 ? 0 : drac_fail(NOT_FOUND, "No processor cores returned");
}

int32_t drac_native_memory(uint64_t *used, uint64_t *total) {
    MEMORYSTATUSEX memory = { .dwLength = sizeof memory };
    if (!GlobalMemoryStatusEx(&memory)) return drac_fail(API_UNAVAILABLE, "GlobalMemoryStatusEx failed with error code %lu", GetLastError());
    *used = memory.ullTotalPhys - memory.ullAvailPhys;
    *total = memory.ullTotalPhys;
    return 0;
}

int32_t drac_native_uptime(int64_t *seconds) {
    *seconds = (int64_t)(GetTickCount64() / 1000);
    return 0;
}

typedef LONG(NTAPI *query_system_fn)(ULONG, void *, ULONG, ULONG *);
typedef LONG(NTAPI *query_process_fn)(HANDLE, ULONG, void *, ULONG, ULONG *);

static FARPROC ntdll_function(const char *name) { return GetProcAddress(GetModuleHandleW(L"ntdll.dll"), name); }

int32_t drac_native_boot_mark(int64_t *mark) {
    query_system_fn query = (query_system_fn)(void *)ntdll_function("NtQuerySystemInformation");
    int64_t times[6] = { 0 }; /* SYSTEM_TIMEOFDAY_INFORMATION, which starts with the boot time. */
    if (!query || query(3, times, sizeof times, NULL) < 0 || times[0] == 0) return drac_fail(API_UNAVAILABLE, "The boot time is unavailable");
    *mark = times[0];
    return 0;
}

/* Whether `image` is `name` with .exe added, in any case. */
static int is_program(const wchar_t *image, size_t length, const char *name) {
    size_t base = strlen(name);
    if (length != base + 4) return 0;
    for (size_t i = 0; i < length; i++) {
        wchar_t c = image[i] >= L'A' && image[i] <= L'Z' ? image[i] + 32 : image[i];
        if (c != (wchar_t)(i < base ? name[i] : ".exe"[i - base])) return 0;
    }
    return 1;
}

/* The start of SYSTEM_PROCESS_INFORMATION. */
typedef struct {
    ULONG next;
    ULONG threads;
    BYTE reserved[48];
    USHORT name_size;
    USHORT name_room;
    const wchar_t *name;
} process_entry;

int64_t drac_native_window_manager(char *out, size_t cap) {
    static const char *const managers[][2] = {
        { "glazewm", "GlazeWM" }, { "komorebi", "Komorebi" }, { "seelen-ui", "Seelen UI" }, { "slu-service", "Seelen UI" }
    };
    query_system_fn query = (query_system_fn)(void *)ntdll_function("NtQuerySystemInformation");
    if (!query) return drac_fail(API_UNAVAILABLE, "NtQuerySystemInformation is unavailable");
    ULONG size = 1 << 20;
    BYTE *list = NULL;
    LONG status;
    int attempt = 0;
    do {
        free(list);
        list = malloc(size);
        if (!list) return drac_fail(OUT_OF_MEMORY, "Out of memory");
        ULONG needed = 0;
        status = query(5, list, size, &needed);
        size = needed + (64 << 10);
    } while (status == (LONG)0xC0000004 && ++attempt < ATTEMPTS); /* STATUS_INFO_LENGTH_MISMATCH */
    if (status < 0) {
        free(list);
        return drac_fail(API_UNAVAILABLE, "NtQuerySystemInformation failed (status 0x%lx)", (ULONG)status);
    }
    const char *found = "DWM";
    for (const process_entry *process = (const process_entry *)list;; process = (const process_entry *)((const BYTE *)process + process->next)) {
        for (size_t i = 0; process->name && i < ARRAYSIZE(managers); i++) {
            if (is_program(process->name, process->name_size / sizeof(wchar_t), managers[i][0])) {
                found = managers[i][1];
                goto done;
            }
        }
        if (process->next == 0) break;
    }
done:
    free(list);
    return drac_text(out, cap, found);
}

static DWORD parent_of(HANDLE process) {
    query_process_fn query = (query_process_fn)(void *)ntdll_function("NtQueryInformationProcess");
    ULONG_PTR basics[6] = { 0 }; /* PROCESS_BASIC_INFORMATION, which ends with the parent's ID. */
    return query && query(process, 0, basics, sizeof basics, NULL) >= 0 ? (DWORD)basics[5] : 0;
}

int64_t drac_native_shell(char *out, size_t cap) {
    static const char *const shells[][2] = { { "cmd", "Command Prompt" },
                                             { "powershell", "PowerShell" },
                                             { "pwsh", "PowerShell Core" },
                                             { "wt", "Windows Terminal" },
                                             { "explorer", "Windows Explorer" } };
    static const char *const msys_shells[][2] = { { "bash", "Bash" },     { "zsh", "Zsh" },   { "fish", "Fish" }, { "sh", "sh" },
                                                  { "ksh", "KornShell" }, { "tcsh", "tcsh" }, { "dash", "dash" } };
    const char *const(*known)[2] = shells;
    size_t count = ARRAYSIZE(shells);
    char text[MAX_PATH];
    DWORD length = GetEnvironmentVariableA("MSYSTEM", text, sizeof text);
    if (length > 0) {
        known = msys_shells;
        count = ARRAYSIZE(msys_shells);
        length = GetEnvironmentVariableA("SHELL", text, sizeof text);
        if (length > 0 && length < sizeof text) {
            char *name = text;
            for (char *c = text; *c; c++) {
                if (*c == '/' || *c == '\\') name = c + 1;
                if (*c >= 'A' && *c <= 'Z') *c += 32;
            }
            size_t end = strlen(name);
            if (end > 4 && strcmp(name + end - 4, ".exe") == 0) name[end - 4] = 0;
            for (size_t i = 0; i < count; i++)
                if (strcmp(name, known[i][0]) == 0) return drac_text(out, cap, known[i][1]);
            return drac_text(out, cap, name);
        }
    }

    FILETIME child, created, unused;
    if (!GetProcessTimes(GetCurrentProcess(), &child, &unused, &unused, &unused)) return drac_text(out, cap, "Unknown");
    DWORD parent = parent_of(GetCurrentProcess());
    for (int depth = 0; depth < 16 && parent != 0; depth++) {
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, parent);
        if (!process) break;
        /* A process younger than its child only has the ID of the one that started it. */
        if (!GetProcessTimes(process, &created, &unused, &unused, &unused) || CompareFileTime(&created, &child) > 0) {
            CloseHandle(process);
            break;
        }
        wchar_t path[MAX_PATH];
        DWORD size = MAX_PATH;
        if (QueryFullProcessImageNameW(process, 0, path, &size)) {
            size_t start = size;
            while (start > 0 && path[start - 1] != L'\\' && path[start - 1] != L'/') start--;
            for (size_t i = 0; i < count; i++) {
                if (is_program(path + start, size - start, known[i][0])) {
                    CloseHandle(process);
                    return drac_text(out, cap, known[i][1]);
                }
            }
        }
        child = created;
        parent = parent_of(process);
        CloseHandle(process);
    }
    return drac_text(out, cap, "Unknown");
}

int64_t drac_native_user(char *out, size_t cap) {
    wchar_t name[257];
    DWORD length = ARRAYSIZE(name);
    if (!GetUserNameW(name, &length)) return drac_fail(NOT_FOUND, "GetUserNameW failed: %lu", GetLastError());
    return wide_text(out, cap, name, -1);
}

int32_t drac_native_console_size(uint32_t *columns, uint32_t *rows) {
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (!GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info)) return drac_fail(NOT_FOUND, "Not a console");
    *columns = (uint32_t)(info.srWindow.Right - info.srWindow.Left + 1);
    *rows = (uint32_t)(info.srWindow.Bottom - info.srWindow.Top + 1);
    return 0;
}

int32_t drac_native_battery(drac_battery *out) {
    SYSTEM_POWER_STATUS power;
    if (!GetSystemPowerStatus(&power)) return drac_fail(API_UNAVAILABLE, "GetSystemPowerStatus failed with error code %lu", GetLastError());
    if (power.BatteryFlag == BATTERY_FLAG_UNKNOWN) return drac_fail(NOT_FOUND, "Battery status unknown");
    if (power.BatteryFlag & BATTERY_FLAG_NO_BATTERY) return drac_fail(NOT_FOUND, "No battery found");
    out->has_percentage = power.BatteryLifePercent != BATTERY_PERCENTAGE_UNKNOWN;
    out->percentage = power.BatteryLifePercent;
    out->status = power.ACLineStatus == 1   ? (power.BatteryLifePercent == 100 ? BATTERY_FULL : BATTERY_CHARGING)
                  : power.ACLineStatus == 0 ? BATTERY_DISCHARGING
                                            : BATTERY_UNKNOWN;
    out->has_remaining = power.BatteryLifeTime != BATTERY_LIFE_UNKNOWN;
    out->remaining_seconds = power.BatteryLifeTime;
    return 0;
}

int32_t drac_native_disk_usage(uint64_t *used, uint64_t *total) {
    wchar_t directory[MAX_PATH];
    UINT length = GetWindowsDirectoryW(directory, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) return drac_fail(IO_ERROR, "Failed to locate Windows directory: %lu", GetLastError());
    ULARGE_INTEGER size, left;
    if (!GetDiskFreeSpaceExW(directory, NULL, &size, &left)) return drac_fail(IO_ERROR, "Failed to get disk usage: %lu", GetLastError());
    *used = size.QuadPart - left.QuadPart;
    *total = size.QuadPart;
    return 0;
}

static char system_drive(void) {
    char directory[MAX_PATH] = { 0 };
    GetSystemDirectoryA(directory, MAX_PATH);
    return directory[0];
}

static void fill_disk(char letter, drac_disk *out) {
    char root[] = { letter, ':', '\\', 0 };
    memset(out, 0, sizeof *out);
    strcpy(out->name, root);
    strcpy(out->mount, root);
    static const char *const types[] = { "Unknown", "Unknown", "Removable", "Fixed", "Network", "CD-ROM", "RAM Disk" };
    UINT type = GetDriveTypeA(root);
    strcpy(out->drive_type, types[type < ARRAYSIZE(types) ? type : 0]);
    /* An empty card reader is no reason for a message box. */
    DWORD mode = 0;
    SetThreadErrorMode(SEM_FAILCRITICALERRORS, &mode);
    if (!GetVolumeInformationA(root, NULL, 0, NULL, NULL, NULL, out->fstype, sizeof out->fstype)) strcpy(out->fstype, "Unknown");
    ULARGE_INTEGER left, size;
    if (GetDiskFreeSpaceExA(root, &left, &size, NULL)) {
        out->total = size.QuadPart;
        out->used = size.QuadPart - left.QuadPart;
    }
    SetThreadErrorMode(mode, NULL);
    out->is_system = letter == system_drive();
}

int32_t drac_native_disks(drac_disk *out, size_t max, uint64_t *count) {
    DWORD drives = GetLogicalDrives();
    if (drives == 0) return drac_fail(IO_ERROR, "Failed to get logical drive strings");
    *count = 0;
    for (int i = 0; i < 26; i++) {
        if (!(drives & (1u << i))) continue;
        if (*count < max) fill_disk((char)('A' + i), &out[*count]);
        (*count)++;
    }
    return 0;
}

int32_t drac_native_system_disk(drac_disk *out) {
    char letter = system_drive();
    if (!letter) return drac_fail(IO_ERROR, "Failed to get system directory");
    fill_disk(letter, out);
    return 0;
}

int32_t drac_native_disk_by_path(const char *path, drac_disk *out) {
    char directory[MAX_PATH] = { 0 };
    char letter = path[0];
    if (path[0] == 0 || path[1] != ':') {
        if (GetCurrentDirectoryA(MAX_PATH, directory) == 0) return drac_fail(IO_ERROR, "Failed to get current directory");
        letter = directory[0];
    }
    fill_disk(letter >= 'a' && letter <= 'z' ? (char)(letter - 32) : letter, out);
    return 0;
}

/* Every network adapter, to be freed; NULL after drac_fail, with its answer in `status`. */
static IP_ADAPTER_ADDRESSES *adapters(int32_t *status) {
    __typeof__(&GetAdaptersAddresses) get = LOAD(L"iphlpapi.dll", GetAdaptersAddresses);
    if (!get) {
        *status = drac_fail(API_UNAVAILABLE, "iphlpapi.dll is unavailable");
        return NULL;
    }
    ULONG size = 15000, result;
    IP_ADAPTER_ADDRESSES *list = NULL;
    int attempt = 0;
    do {
        free(list);
        list = malloc(size);
        if (!list) {
            *status = drac_fail(OUT_OF_MEMORY, "Out of memory");
            return NULL;
        }
        result = get(AF_UNSPEC, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER |
                         GAA_FLAG_SKIP_FRIENDLY_NAME, NULL, list, &size);
    } while (result == ERROR_BUFFER_OVERFLOW && ++attempt < ATTEMPTS);
    if (result == NO_ERROR) return list;
    free(list);
    *status = drac_fail(NETWORK_ERROR, "GetAdaptersAddresses failed with error: %lu", result);
    return NULL;
}

static uint8_t iface_kind(ULONG type) { return type == IF_TYPE_TUNNEL ? IFACE_TUNNEL : type == IF_TYPE_PPP ? IFACE_PPP : IFACE_OTHER; }

static void fill_iface(const IP_ADAPTER_ADDRESSES *adapter, drac_iface *out) {
    memset(out, 0, sizeof *out);
    drac_text(out->name, sizeof out->name, adapter->AdapterName);
    if (adapter->Description) wide_text(out->description, sizeof out->description, adapter->Description, -1);
    out->kind = iface_kind(adapter->IfType);
    out->is_up = adapter->OperStatus == IfOperStatusUp;
    out->is_loopback = adapter->IfType == IF_TYPE_SOFTWARE_LOOPBACK;
    const BYTE *mac = adapter->PhysicalAddress;
    if (adapter->PhysicalAddressLength == 6)
        snprintf(out->mac, sizeof out->mac, "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    for (const IP_ADAPTER_UNICAST_ADDRESS *address = adapter->FirstUnicastAddress; address; address = address->Next) {
        if (address->Address.lpSockaddr->sa_family != AF_INET) continue;
        const BYTE *ip = (const BYTE *)&((const struct sockaddr_in *)address->Address.lpSockaddr)->sin_addr;
        snprintf(out->ipv4, sizeof out->ipv4, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
    }
}

int32_t drac_native_ifaces(drac_iface *out, size_t max, uint64_t *count) {
    int32_t status = 0;
    IP_ADAPTER_ADDRESSES *list = adapters(&status);
    *count = 0;
    for (const IP_ADAPTER_ADDRESSES *adapter = list; adapter; adapter = adapter->Next) {
        if (*count < max) fill_iface(adapter, &out[*count]);
        (*count)++;
    }
    free(list);
    return status;
}

/* Without addresses, which is several times faster. Has filters and miniports too: drac_native_has_ip
 * tells those from adapters that carry traffic. */
int32_t drac_native_adapters(drac_iface *out, size_t max, uint64_t *count) {
    __typeof__(&GetIfTable2Ex) get_table = LOAD(L"iphlpapi.dll", GetIfTable2Ex);
    __typeof__(&FreeMibTable) free_table = LOAD(L"iphlpapi.dll", FreeMibTable);
    if (!get_table || !free_table) return drac_fail(API_UNAVAILABLE, "iphlpapi.dll is unavailable");
    MIB_IF_TABLE2 *table = NULL;
    /* Older versions only have the table with statistics. */
    DWORD result = get_table(MibIfTableNormalWithoutStatistics, &table);
    if (result != NO_ERROR) result = get_table(MibIfTableNormal, &table);
    if (result != NO_ERROR) return drac_fail(NETWORK_ERROR, "GetIfTable2Ex failed with error: %lu", result);
    *count = table->NumEntries;
    for (ULONG i = 0; i < table->NumEntries && i < max; i++) {
        const MIB_IF_ROW2 *row = &table->Table[i];
        const GUID *id = &row->InterfaceGuid;
        memset(&out[i], 0, sizeof out[i]);
        snprintf(out[i].name, sizeof out[i].name, "{%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}", id->Data1, id->Data2, id->Data3,
                 id->Data4[0], id->Data4[1], id->Data4[2], id->Data4[3], id->Data4[4], id->Data4[5], id->Data4[6], id->Data4[7]);
        wide_text(out[i].description, sizeof out[i].description, row->Description, -1);
        out[i].index = row->InterfaceIndex;
        out[i].kind = iface_kind(row->Type);
        out[i].is_up = row->OperStatus == IfOperStatusUp;
        out[i].is_loopback = row->Type == IF_TYPE_SOFTWARE_LOOPBACK;
    }
    free_table(table);
    return 0;
}

int32_t drac_native_has_ip(uint32_t index) {
    __typeof__(&GetIpInterfaceEntry) get_entry = LOAD(L"iphlpapi.dll", GetIpInterfaceEntry);
    const ADDRESS_FAMILY families[] = { AF_INET, AF_INET6 };
    for (int i = 0; get_entry && i < 2; i++) {
        MIB_IPINTERFACE_ROW row = { .Family = families[i], .InterfaceIndex = index };
        if (get_entry(&row) == NO_ERROR) return 1;
    }
    return 0;
}

int32_t drac_native_primary_iface(drac_iface *out) {
    MIB_IPFORWARDROW route;
    __typeof__(&GetBestRoute) best_route = LOAD(L"iphlpapi.dll", GetBestRoute);
    if (!best_route) return drac_fail(API_UNAVAILABLE, "iphlpapi.dll is unavailable");
    DWORD result = best_route(0x08080808, 0, &route);
    if (result != NO_ERROR) return drac_fail(NETWORK_ERROR, "GetBestRoute failed with error: %lu", result);
    int32_t status = 0;
    IP_ADAPTER_ADDRESSES *list = adapters(&status);
    if (!list) return status;
    status = drac_fail(NOT_FOUND, "Could not find details for the primary network interface.");
    for (const IP_ADAPTER_ADDRESSES *adapter = list; adapter; adapter = adapter->Next) {
        if (adapter->IfIndex != route.dwForwardIfIndex) continue;
        fill_iface(adapter, out);
        status = 0;
        break;
    }
    free(list);
    return status;
}

int32_t drac_native_displays(drac_display *out, size_t max, uint64_t *count) {
    __typeof__(&GetDisplayConfigBufferSizes) get_sizes = LOAD(L"user32.dll", GetDisplayConfigBufferSizes);
    __typeof__(&QueryDisplayConfig) query = LOAD(L"user32.dll", QueryDisplayConfig);
    if (!get_sizes || !query) return drac_fail(API_UNAVAILABLE, "QueryDisplayConfig is unavailable");
    DISPLAYCONFIG_PATH_INFO *paths = NULL;
    DISPLAYCONFIG_MODE_INFO *modes = NULL;
    UINT32 path_count, mode_count;
    LONG result;
    int attempt = 0;
    do {
        free(paths);
        free(modes);
        result = get_sizes(QDC_ONLY_ACTIVE_PATHS, &path_count, &mode_count);
        if (result != ERROR_SUCCESS) return drac_fail(API_UNAVAILABLE, "GetDisplayConfigBufferSizes failed: %ld", result);
        paths = calloc(path_count + 1, sizeof *paths);
        modes = calloc(mode_count + 1, sizeof *modes);
        if (!paths || !modes) {
            free(paths);
            free(modes);
            return drac_fail(OUT_OF_MEMORY, "Out of memory");
        }
        result = query(QDC_ONLY_ACTIVE_PATHS, &path_count, paths, &mode_count, modes, NULL);
    } while (result == ERROR_INSUFFICIENT_BUFFER && ++attempt < ATTEMPTS);
    int32_t status = result == ERROR_SUCCESS ? 0 : drac_fail(API_UNAVAILABLE, "QueryDisplayConfig failed: %ld", result);
    *count = 0;
    for (UINT32 i = 0; status == 0 && i < path_count; i++) {
        if (!(paths[i].flags & DISPLAYCONFIG_PATH_ACTIVE)) continue;
        UINT32 target = paths[i].targetInfo.modeInfoIdx, source = paths[i].sourceInfo.modeInfoIdx;
        if (target >= mode_count || source >= mode_count) {
            status = drac_fail(PARSE_ERROR, "Invalid display mode index");
        } else if (modes[target].infoType != DISPLAYCONFIG_MODE_INFO_TYPE_TARGET || modes[source].infoType != DISPLAYCONFIG_MODE_INFO_TYPE_SOURCE) {
            status = drac_fail(PARSE_ERROR, "Unexpected display mode type");
        } else {
            const DISPLAYCONFIG_VIDEO_SIGNAL_INFO *signal = &modes[target].targetMode.targetVideoSignalInfo;
            /* The signal's own rates are placeholders on virtual displays. */
            const DISPLAYCONFIG_RATIONAL *rate = &paths[i].targetInfo.refreshRate;
            POINTL position = modes[source].sourceMode.position;
            if (*count < max)
                out[*count] = (drac_display){ .id = paths[i].targetInfo.id,
                                              .width = signal->activeSize.cx,
                                              .height = signal->activeSize.cy,
                                              .refresh_hz = rate->Denominator > 0 ? (double)rate->Numerator / rate->Denominator : 0,
                                              .is_primary = position.x == 0 && position.y == 0 };
            (*count)++;
        }
    }
    free(paths);
    free(modes);
    if (status == 0 && *count == 0) return drac_fail(NOT_FOUND, "No active displays found");
    return status;
}

int32_t drac_native_primary_display(drac_display *out) {
    drac_display displays[32];
    uint64_t count;
    int32_t status = drac_native_displays(displays, ARRAYSIZE(displays), &count);
    if (status != 0) return status;
    for (uint64_t i = 0; i < count && i < ARRAYSIZE(displays); i++) {
        if (!displays[i].is_primary) continue;
        *out = displays[i];
        return 0;
    }
    return drac_fail(NOT_FOUND, "No primary display found");
}
