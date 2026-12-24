#include <stdint.h>
#include <string.h>

#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>

#include "draconis_c.h"

#define SYSTEM_INFO_MT "draconis.SystemInfo"
#define PLUGIN_MT      "draconis.Plugin"

typedef struct {
    DracCacheManager* mgr;
} SystemInfo;

typedef struct {
    DracPlugin* handle;
} Plugin;

static const char* error_message(DracErrorCode code) {
    switch (code) {
      case DRAC_ERROR_API_UNAVAILABLE:     return "API unavailable";
      case DRAC_ERROR_CONFIGURATION_ERROR: return "Configuration error";
      case DRAC_ERROR_CORRUPTED_DATA:      return "Corrupted data";
      case DRAC_ERROR_INTERNAL_ERROR:      return "Internal error";
      case DRAC_ERROR_INVALID_ARGUMENT:    return "Invalid argument";
      case DRAC_ERROR_IO_ERROR:            return "I/O error";
      case DRAC_ERROR_NETWORK_ERROR:       return "Network error";
      case DRAC_ERROR_NOT_FOUND:           return "Not found";
      case DRAC_ERROR_NOT_SUPPORTED:       return "Not supported";
      case DRAC_ERROR_OTHER:               return "Other error";
      case DRAC_ERROR_OUT_OF_MEMORY:       return "Out of memory";
      case DRAC_ERROR_PARSE_ERROR:         return "Parse error";
      case DRAC_ERROR_PERMISSION_DENIED:   return "Permission denied";
      case DRAC_ERROR_PERMISSION_REQUIRED: return "Permission required";
      case DRAC_ERROR_PLATFORM_SPECIFIC:   return "Platform specific error";
      case DRAC_ERROR_RESOURCE_EXHAUSTED:  return "Resource exhausted";
      case DRAC_ERROR_TIMEOUT:             return "Timeout";
      case DRAC_ERROR_UNAVAILABLE_FEATURE: return "Unavailable feature";
      case DRAC_SUCCESS:                   return "Success";
      default:                             return "Unknown error";
    }
}

static void check(lua_State* L, DracErrorCode code) {
    if (code == DRAC_SUCCESS)
        return;
    luaL_error(L, "%s (%d)", error_message(code), (int)code);
}

typedef DracErrorCode (*StringGetter)(DracCacheManager*, char**);

static void push_get_string(lua_State* L, DracCacheManager* mgr, StringGetter func) {
    char*         out  = NULL;
    DracErrorCode code = func(mgr, &out);
    check(L, code);
    if (out) {
        lua_pushstring(L, out);
        DracFreeString(out);
    } else {
        lua_pushliteral(L, "");
    }
}

static void push_resource_usage(lua_State* L, const DracResourceUsage* usage) {
    lua_createtable(L, 0, 2);
    lua_pushinteger(L, (lua_Integer)usage->usedBytes);
    lua_setfield(L, -2, "used_bytes");
    lua_pushinteger(L, (lua_Integer)usage->totalBytes);
    lua_setfield(L, -2, "total_bytes");
}

static void push_cpu_cores(lua_State* L, const DracCPUCores* cores) {
    lua_createtable(L, 0, 2);
    lua_pushinteger(L, (lua_Integer)cores->physical);
    lua_setfield(L, -2, "physical");
    lua_pushinteger(L, (lua_Integer)cores->logical);
    lua_setfield(L, -2, "logical");
}

static void push_os_info(lua_State* L, const DracOSInfo* info) {
    lua_createtable(L, 0, 3);
    lua_pushstring(L, info->name ? info->name : "");
    lua_setfield(L, -2, "name");
    lua_pushstring(L, info->version ? info->version : "");
    lua_setfield(L, -2, "version");
    lua_pushstring(L, info->id ? info->id : "");
    lua_setfield(L, -2, "id");
}

static void push_disk_info(lua_State* L, const DracDiskInfo* info) {
    lua_createtable(L, 0, 7);
    lua_pushstring(L, info->name ? info->name : "");
    lua_setfield(L, -2, "name");
    lua_pushstring(L, info->mountPoint ? info->mountPoint : "");
    lua_setfield(L, -2, "mount_point");
    lua_pushstring(L, info->filesystem ? info->filesystem : "");
    lua_setfield(L, -2, "filesystem");
    lua_pushstring(L, info->driveType ? info->driveType : "");
    lua_setfield(L, -2, "drive_type");
    lua_pushinteger(L, (lua_Integer)info->totalBytes);
    lua_setfield(L, -2, "total_bytes");
    lua_pushinteger(L, (lua_Integer)info->usedBytes);
    lua_setfield(L, -2, "used_bytes");
    lua_pushboolean(L, info->isSystemDrive ? 1 : 0);
    lua_setfield(L, -2, "is_system_drive");
}

static void push_display_info(lua_State* L, const DracDisplayInfo* info) {
    lua_createtable(L, 0, 5);
    lua_pushinteger(L, (lua_Integer)info->id);
    lua_setfield(L, -2, "id");
    lua_pushinteger(L, (lua_Integer)info->width);
    lua_setfield(L, -2, "width");
    lua_pushinteger(L, (lua_Integer)info->height);
    lua_setfield(L, -2, "height");
    lua_pushnumber(L, (lua_Number)info->refreshRate);
    lua_setfield(L, -2, "refresh_rate");
    lua_pushboolean(L, info->isPrimary ? 1 : 0);
    lua_setfield(L, -2, "is_primary");
}

static void push_network_interface(lua_State* L, const DracNetworkInterface* iface) {
    lua_createtable(L, 0, 6);
    lua_pushstring(L, iface->name ? iface->name : "");
    lua_setfield(L, -2, "name");
    if (iface->ipv4Address) {
        lua_pushstring(L, iface->ipv4Address);
        lua_setfield(L, -2, "ipv4_address");
    }
    if (iface->ipv6Address) {
        lua_pushstring(L, iface->ipv6Address);
        lua_setfield(L, -2, "ipv6_address");
    }
    if (iface->macAddress) {
        lua_pushstring(L, iface->macAddress);
        lua_setfield(L, -2, "mac_address");
    }
    lua_pushboolean(L, iface->isUp ? 1 : 0);
    lua_setfield(L, -2, "is_up");
    lua_pushboolean(L, iface->isLoopback ? 1 : 0);
    lua_setfield(L, -2, "is_loopback");
}

static void push_battery(lua_State* L, const DracBattery* bat) {
    lua_createtable(L, 0, 3);
    lua_pushinteger(L, (lua_Integer)bat->status);
    lua_setfield(L, -2, "status");
    if (bat->percentage != UINT8_MAX) {
        lua_pushinteger(L, (lua_Integer)bat->percentage);
        lua_setfield(L, -2, "percentage");
    }
    if (bat->timeRemainingSecs >= 0) {
        lua_pushinteger(L, (lua_Integer)bat->timeRemainingSecs);
        lua_setfield(L, -2, "time_remaining_secs");
    }
}

static void push_plugin_field_value(lua_State* L, const DracPluginFieldValue* value) {
    switch (value->type) {
      case DRAC_PLUGIN_FIELD_BOOL:
        lua_pushboolean(L, value->boolValue ? 1 : 0);
        break;
      case DRAC_PLUGIN_FIELD_I64:
        lua_pushinteger(L, (lua_Integer)value->i64Value);
        break;
      case DRAC_PLUGIN_FIELD_U64:
        lua_pushinteger(L, (lua_Integer)value->u64Value);
        break;
      case DRAC_PLUGIN_FIELD_F64:
        lua_pushnumber(L, (lua_Number)value->f64Value);
        break;
      case DRAC_PLUGIN_FIELD_STRING:
        lua_pushstring(L, value->stringValue ? value->stringValue : "");
        break;
      case DRAC_PLUGIN_FIELD_ARRAY: {
        lua_createtable(L, (int)value->arrayValue.count, 0);
        for (size_t i = 0; i < value->arrayValue.count; ++i) {
            push_plugin_field_value(L, &value->arrayValue.items[i]);
            lua_rawseti(L, -2, (lua_Integer)(i + 1));
        }
        break;
      }
      case DRAC_PLUGIN_FIELD_OBJECT: {
        lua_createtable(L, 0, (int)value->objectValue.count);
        for (size_t i = 0; i < value->objectValue.count; ++i) {
            const DracPluginField* field = &value->objectValue.items[i];
            lua_pushstring(L, field->key ? field->key : "");
            push_plugin_field_value(L, &field->value);
            lua_settable(L, -3);
        }
        break;
      }
      default:
        lua_pushnil(L);
        break;
    }
}

static SystemInfo* check_system_info(lua_State* L, int index) {
    return (SystemInfo*)luaL_checkudata(L, index, SYSTEM_INFO_MT);
}

static Plugin* check_plugin(lua_State* L, int index) {
    return (Plugin*)luaL_checkudata(L, index, PLUGIN_MT);
}

static int system_info_new(lua_State* L) {
    SystemInfo* self = (SystemInfo*)lua_newuserdatauv(L, sizeof(SystemInfo), 0);
    self->mgr       = NULL;
    luaL_setmetatable(L, SYSTEM_INFO_MT);
    self->mgr = DracCreateCacheManager();
    if (!self->mgr)
        return luaL_error(L, "std::bad_alloc");
    return 1;
}

static int system_info_gc(lua_State* L) {
    SystemInfo* self = check_system_info(L, 1);
    if (self->mgr) {
        DracDestroyCacheManager(self->mgr);
        self->mgr = NULL;
    }
    return 0;
}

static int system_info_get_mem_info(lua_State* L) {
    SystemInfo*       self = check_system_info(L, 1);
    DracResourceUsage usage = {0};
    check(L, DracGetMemInfo(self->mgr, &usage));
    push_resource_usage(L, &usage);
    return 1;
}

static int system_info_get_cpu_cores(lua_State* L) {
    SystemInfo*  self  = check_system_info(L, 1);
    DracCPUCores cores = {0};
    check(L, DracGetCpuCores(self->mgr, &cores));
    push_cpu_cores(L, &cores);
    return 1;
}

static int system_info_get_os(lua_State* L) {
    SystemInfo* self = check_system_info(L, 1);
    DracOSInfo  info = {0};
    check(L, DracGetOperatingSystem(self->mgr, &info));
    push_os_info(L, &info);
    DracFreeOSInfo(&info);
    return 1;
}

static int system_info_get_desktop_environment(lua_State* L) {
    SystemInfo* self = check_system_info(L, 1);
    push_get_string(L, self->mgr, DracGetDesktopEnvironment);
    return 1;
}

static int system_info_get_window_manager(lua_State* L) {
    SystemInfo* self = check_system_info(L, 1);
    push_get_string(L, self->mgr, DracGetWindowManager);
    return 1;
}

static int system_info_get_shell(lua_State* L) {
    SystemInfo* self = check_system_info(L, 1);
    push_get_string(L, self->mgr, DracGetShell);
    return 1;
}

static int system_info_get_host(lua_State* L) {
    SystemInfo* self = check_system_info(L, 1);
    push_get_string(L, self->mgr, DracGetHost);
    return 1;
}

static int system_info_get_cpu_model(lua_State* L) {
    SystemInfo* self = check_system_info(L, 1);
    push_get_string(L, self->mgr, DracGetCPUModel);
    return 1;
}

static int system_info_get_gpu_model(lua_State* L) {
    SystemInfo* self = check_system_info(L, 1);
    push_get_string(L, self->mgr, DracGetGPUModel);
    return 1;
}

static int system_info_get_kernel_version(lua_State* L) {
    SystemInfo* self = check_system_info(L, 1);
    push_get_string(L, self->mgr, DracGetKernelVersion);
    return 1;
}

static int system_info_get_disk_usage(lua_State* L) {
    SystemInfo*       self  = check_system_info(L, 1);
    DracResourceUsage usage = {0};
    check(L, DracGetDiskUsage(self->mgr, &usage));
    push_resource_usage(L, &usage);
    return 1;
}

static int system_info_get_disks(lua_State* L) {
    SystemInfo*      self = check_system_info(L, 1);
    DracDiskInfoList list = {0};
    check(L, DracGetDisks(self->mgr, &list));
    lua_createtable(L, (int)list.count, 0);
    for (size_t i = 0; i < list.count; ++i) {
        push_disk_info(L, &list.items[i]);
        lua_rawseti(L, -2, (lua_Integer)(i + 1));
    }
    DracFreeDiskInfoList(&list);
    return 1;
}

static int system_info_get_system_disk(lua_State* L) {
    SystemInfo*   self = check_system_info(L, 1);
    DracDiskInfo  info = {0};
    check(L, DracGetSystemDisk(self->mgr, &info));
    push_disk_info(L, &info);
    DracFreeDiskInfo(&info);
    return 1;
}

static int system_info_get_outputs(lua_State* L) {
    SystemInfo*         self = check_system_info(L, 1);
    DracDisplayInfoList list = {0};
    check(L, DracGetOutputs(self->mgr, &list));
    lua_createtable(L, (int)list.count, 0);
    for (size_t i = 0; i < list.count; ++i) {
        push_display_info(L, &list.items[i]);
        lua_rawseti(L, -2, (lua_Integer)(i + 1));
    }
    DracFreeDisplayInfoList(&list);
    return 1;
}

static int system_info_get_primary_output(lua_State* L) {
    SystemInfo*     self = check_system_info(L, 1);
    DracDisplayInfo info = {0};
    check(L, DracGetPrimaryOutput(self->mgr, &info));
    push_display_info(L, &info);
    return 1;
}

static int system_info_get_network_interfaces(lua_State* L) {
    SystemInfo*              self = check_system_info(L, 1);
    DracNetworkInterfaceList list = {0};
    check(L, DracGetNetworkInterfaces(self->mgr, &list));
    lua_createtable(L, (int)list.count, 0);
    for (size_t i = 0; i < list.count; ++i) {
        push_network_interface(L, &list.items[i]);
        lua_rawseti(L, -2, (lua_Integer)(i + 1));
    }
    DracFreeNetworkInterfaceList(&list);
    return 1;
}

static int system_info_get_primary_network_interface(lua_State* L) {
    SystemInfo*          self  = check_system_info(L, 1);
    DracNetworkInterface iface = {0};
    check(L, DracGetPrimaryNetworkInterface(self->mgr, &iface));
    push_network_interface(L, &iface);
    DracFreeNetworkInterface(&iface);
    return 1;
}

static int system_info_get_battery(lua_State* L) {
    SystemInfo* self = check_system_info(L, 1);
    DracBattery bat  = {0};
    check(L, DracGetBatteryInfo(self->mgr, &bat));
    push_battery(L, &bat);
    return 1;
}

static const luaL_Reg system_info_methods[] = {
    {"get_mem_info",                  system_info_get_mem_info},
    {"get_cpu_cores",                 system_info_get_cpu_cores},
    {"get_os",                        system_info_get_os},
    {"get_desktop_environment",       system_info_get_desktop_environment},
    {"get_window_manager",            system_info_get_window_manager},
    {"get_shell",                     system_info_get_shell},
    {"get_host",                      system_info_get_host},
    {"get_cpu_model",                 system_info_get_cpu_model},
    {"get_gpu_model",                 system_info_get_gpu_model},
    {"get_kernel_version",            system_info_get_kernel_version},
    {"get_disk_usage",                system_info_get_disk_usage},
    {"get_disks",                     system_info_get_disks},
    {"get_system_disk",               system_info_get_system_disk},
    {"get_outputs",                   system_info_get_outputs},
    {"get_primary_output",            system_info_get_primary_output},
    {"get_network_interfaces",        system_info_get_network_interfaces},
    {"get_primary_network_interface", system_info_get_primary_network_interface},
    {"get_battery",                   system_info_get_battery},
    {NULL,                            NULL}
};

static int plugin_gc(lua_State* L) {
    Plugin* self = check_plugin(L, 1);
    if (self->handle) {
        DracUnloadPlugin(self->handle);
        self->handle = NULL;
    }
    return 0;
}

static int plugin_initialize(lua_State* L) {
    Plugin*     self = check_plugin(L, 1);
    SystemInfo* sys  = check_system_info(L, 2);
    if (!self->handle || !sys->mgr)
        return luaL_error(L, "Invalid plugin or cache");
    DracErrorCode code = DracPluginInitialize(self->handle, sys->mgr);
    if (code != DRAC_SUCCESS)
        return luaL_error(L, "Plugin initialize failed with code %d", (int)code);
    return 0;
}

static int plugin_is_enabled(lua_State* L) {
    Plugin* self = check_plugin(L, 1);
    lua_pushboolean(L, (self->handle && DracPluginIsEnabled(self->handle)) ? 1 : 0);
    return 1;
}

static int plugin_is_ready(lua_State* L) {
    Plugin* self = check_plugin(L, 1);
    lua_pushboolean(L, (self->handle && DracPluginIsReady(self->handle)) ? 1 : 0);
    return 1;
}

static int plugin_collect_data(lua_State* L) {
    Plugin*     self = check_plugin(L, 1);
    SystemInfo* sys  = check_system_info(L, 2);
    if (!self->handle || !sys->mgr)
        return luaL_error(L, "Invalid plugin or cache");
    DracErrorCode code = DracPluginCollectData(self->handle, sys->mgr);
    if (code != DRAC_SUCCESS)
        return luaL_error(L, "Plugin collectData failed with code %d", (int)code);
    return 0;
}

static int plugin_get_fields(lua_State* L) {
    Plugin* self = check_plugin(L, 1);
    lua_createtable(L, 0, 0);
    if (!self->handle)
        return 1;

    DracPluginFieldList fields = DracPluginGetFields(self->handle);
    if (!fields.items || fields.count == 0) {
        DracFreePluginFieldList(&fields);
        return 1;
    }

    for (size_t i = 0; i < fields.count; ++i) {
        const DracPluginField* field = &fields.items[i];
        if (field->key) {
            lua_pushstring(L, field->key);
            push_plugin_field_value(L, &field->value);
            lua_settable(L, -3);
        }
    }

    DracFreePluginFieldList(&fields);
    return 1;
}

static int plugin_get_last_error(lua_State* L) {
    Plugin* self = check_plugin(L, 1);
    if (!self->handle) {
        lua_pushliteral(L, "");
        return 1;
    }
    char* err = DracPluginGetLastError(self->handle);
    if (!err) {
        lua_pushliteral(L, "");
        return 1;
    }
    lua_pushstring(L, err);
    DracFreeString(err);
    return 1;
}

static const luaL_Reg plugin_methods[] = {
    {"initialize",   plugin_initialize},
    {"is_enabled",   plugin_is_enabled},
    {"is_ready",     plugin_is_ready},
    {"collect_data", plugin_collect_data},
    {"get_fields",   plugin_get_fields},
    {"get_last_error", plugin_get_last_error},
    {NULL,           NULL}
};

/* Before loading the plugin: this can raise a memory error, and then nobody would unload it. */
static Plugin* push_plugin_userdata(lua_State* L) {
    Plugin* self = (Plugin*)lua_newuserdatauv(L, sizeof(Plugin), 0);
    self->handle = NULL;
    luaL_setmetatable(L, PLUGIN_MT);
    return self;
}

static int lua_get_uptime(lua_State* L) {
    lua_pushinteger(L, (lua_Integer)DracGetUptime());
    return 1;
}

static int lua_init_static_plugins(lua_State* L) {
    lua_pushinteger(L, (lua_Integer)DracInitStaticPlugins());
    return 1;
}

static int lua_init_plugin_manager(lua_State* L) {
    (void)L;
    DracInitPluginManager();
    return 0;
}

static int lua_shutdown_plugin_manager(lua_State* L) {
    (void)L;
    DracShutdownPluginManager();
    return 0;
}

static int lua_add_plugin_search_path(lua_State* L) {
    const char* path = luaL_checkstring(L, 1);
    DracAddPluginSearchPath(path);
    return 0;
}

static int lua_load_plugin(lua_State* L) {
    const char* name = luaL_checkstring(L, 1);
    Plugin*     self = push_plugin_userdata(L);
    self->handle     = DracLoadPlugin(name);
    if (!self->handle)
        return luaL_error(L, "Failed to load plugin: %s", name);
    return 1;
}

static int lua_load_plugin_from_path(lua_State* L) {
    const char* path = luaL_checkstring(L, 1);
    Plugin*     self = push_plugin_userdata(L);
    self->handle     = DracLoadPluginFromPath(path);
    if (!self->handle)
        return luaL_error(L, "Failed to load plugin from path: %s", path);
    return 1;
}

static const luaL_Reg module_functions[] = {
    {"get_uptime",               lua_get_uptime},
    {"init_static_plugins",      lua_init_static_plugins},
    {"init_plugin_manager",      lua_init_plugin_manager},
    {"shutdown_plugin_manager",  lua_shutdown_plugin_manager},
    {"add_plugin_search_path",   lua_add_plugin_search_path},
    {"load_plugin",              lua_load_plugin},
    {"load_plugin_from_path",    lua_load_plugin_from_path},
    {NULL,                       NULL}
};

static void set_enum(lua_State* L, const char* name, const char* const* labels,
                     const int* values, size_t count) {
    lua_createtable(L, 0, (int)count);
    for (size_t i = 0; i < count; ++i) {
        lua_pushinteger(L, (lua_Integer)values[i]);
        lua_setfield(L, -2, labels[i]);
    }
    lua_setfield(L, -2, name);
}

static void push_system_info_type(lua_State* L) {
    lua_createtable(L, 0, 20);
    luaL_setfuncs(L, system_info_methods, 0);
    lua_pushcfunction(L, system_info_new);
    lua_setfield(L, -2, "new");

    luaL_newmetatable(L, SYSTEM_INFO_MT);
    lua_pushvalue(L, -2);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, system_info_gc);
    lua_setfield(L, -2, "__gc");
    lua_pop(L, 1);

    lua_createtable(L, 0, 1);
    lua_pushcfunction(L, system_info_new);
    lua_setfield(L, -2, "__call");
    lua_setmetatable(L, -2);
}

static void push_plugin_type(lua_State* L) {
    lua_createtable(L, 0, 6);
    luaL_setfuncs(L, plugin_methods, 0);

    luaL_newmetatable(L, PLUGIN_MT);
    lua_pushvalue(L, -2);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, plugin_gc);
    lua_setfield(L, -2, "__gc");
    lua_pop(L, 1);
}

#if defined(_WIN32) || defined(__CYGWIN__)
  #define DRAC_LUA_API __declspec(dllexport)
#else
  #define DRAC_LUA_API __attribute__((visibility("default")))
#endif

DRAC_LUA_API int luaopen_draconis(lua_State* L) {
    static const char* const error_labels[] = {
        "ApiUnavailable",     "ConfigurationError", "CorruptedData",
        "InternalError",      "InvalidArgument",    "IoError",
        "NetworkError",       "NotFound",           "NotSupported",
        "Other",              "OutOfMemory",        "ParseError",
        "PermissionDenied",   "PermissionRequired", "PlatformSpecific",
        "ResourceExhausted",  "Timeout",            "UnavailableFeature",
        "Success",
    };
    static const int error_values[] = {
        DRAC_ERROR_API_UNAVAILABLE,     DRAC_ERROR_CONFIGURATION_ERROR,
        DRAC_ERROR_CORRUPTED_DATA,      DRAC_ERROR_INTERNAL_ERROR,
        DRAC_ERROR_INVALID_ARGUMENT,    DRAC_ERROR_IO_ERROR,
        DRAC_ERROR_NETWORK_ERROR,       DRAC_ERROR_NOT_FOUND,
        DRAC_ERROR_NOT_SUPPORTED,       DRAC_ERROR_OTHER,
        DRAC_ERROR_OUT_OF_MEMORY,       DRAC_ERROR_PARSE_ERROR,
        DRAC_ERROR_PERMISSION_DENIED,   DRAC_ERROR_PERMISSION_REQUIRED,
        DRAC_ERROR_PLATFORM_SPECIFIC,   DRAC_ERROR_RESOURCE_EXHAUSTED,
        DRAC_ERROR_TIMEOUT,             DRAC_ERROR_UNAVAILABLE_FEATURE,
        DRAC_SUCCESS,
    };
    static const char* const battery_labels[] = {
        "Unknown", "Charging", "Discharging", "Full", "NotPresent",
    };
    static const int battery_values[] = {
        DRAC_BATTERY_UNKNOWN, DRAC_BATTERY_CHARGING, DRAC_BATTERY_DISCHARGING,
        DRAC_BATTERY_FULL,    DRAC_BATTERY_NOT_PRESENT,
    };

    lua_createtable(L, 0, 14);
    luaL_setfuncs(L, module_functions, 0);

    set_enum(L, "ErrorCode", error_labels, error_values,
             sizeof(error_values) / sizeof(error_values[0]));
    set_enum(L, "BatteryStatus", battery_labels, battery_values,
             sizeof(battery_values) / sizeof(battery_values[0]));

    push_system_info_type(L);
    lua_setfield(L, -2, "SystemInfo");

    push_plugin_type(L);
    lua_setfield(L, -2, "Plugin");

    return 1;
}
